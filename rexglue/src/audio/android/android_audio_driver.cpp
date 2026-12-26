/**
 ******************************************************************************
 * ReXGlue runtime - Android audio backend                                    *
 ******************************************************************************
 *
 * Real low-latency AAudio output. AAudio runs DataCallback() on the platform
 * FAST/high-priority audio thread (off the game's cores). The callback drains
 * guest-submitted frames into the device buffer and releases the client
 * semaphore at the hardware consumption rate, which both paces the guest and
 * keeps it producing - no normal-priority `sleep_until` thread, and actual
 * sound instead of discarded output.
 */

#include <rex/audio/android/android_audio_driver.h>

#include <aaudio/AAudio.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>

#include <rex/audio/conversion.h>
#include <rex/cvar.h>
#include <rex/logging.h>

// Defined by the SDL driver (always compiled in); reused here so the Android
// path honours the same mute toggle.
REXCVAR_DECLARE(bool, audio_mute);
REXCVAR_DECLARE(int32_t, audio_volume);

REXCVAR_DEFINE_BOOL(audio_health_log, true, "Audio",
                    "Android: log a GEAUDIO health line every 10 seconds (dropouts, device "
                    "underruns, queue depth, callback timing)");
REXCVAR_DEFINE_BOOL(audio_adaptive_buffer, true, "Audio",
                    "Android: give the sound device one more burst of buffer each time it "
                    "reports an underrun, instead of staying at the smallest size");
REXCVAR_DEFINE_BOOL(audio_underrun_fade, true, "Audio",
                    "Android: fade out and back in around a dropout instead of cutting to "
                    "silence, which is heard as a click");

namespace rex::audio::android {

namespace {

// About 5 ms at 48 kHz: long enough to remove the click, short enough not to be
// heard as a fade.
constexpr uint32_t kUnderrunFadeFrames = 240;
constexpr int64_t kHealthPeriodNs = 10LL * 1000 * 1000 * 1000;

// Monotonic time. A vDSO read on Android: no system call, safe in the callback.
int64_t MonotonicNs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void StoreMax(std::atomic<uint32_t>& target, uint32_t value) {
  uint32_t seen = target.load(std::memory_order_relaxed);
  while (value > seen &&
         !target.compare_exchange_weak(seen, value, std::memory_order_relaxed)) {
  }
}

void StoreMin(std::atomic<uint32_t>& target, uint32_t value) {
  uint32_t seen = target.load(std::memory_order_relaxed);
  while (value < seen &&
         !target.compare_exchange_weak(seen, value, std::memory_order_relaxed)) {
  }
}

const char* PerformanceModeName(aaudio_performance_mode_t mode) {
  switch (mode) {
    case AAUDIO_PERFORMANCE_MODE_LOW_LATENCY:
      return "LOW_LATENCY";
    case AAUDIO_PERFORMANCE_MODE_POWER_SAVING:
      return "POWER_SAVING";
    case AAUDIO_PERFORMANCE_MODE_NONE:
      return "NONE";
    default:
      return "?";
  }
}

}  // namespace

AndroidAudioDriver::AndroidAudioDriver(memory::Memory* memory,
                                       rex::thread::Semaphore* semaphore)
    : AudioDriver(memory), semaphore_(semaphore) {}

AndroidAudioDriver::~AndroidAudioDriver() { Shutdown(); }

bool AndroidAudioDriver::Initialize() {
  if (running_.load()) {
    return true;
  }
  running_.store(true);
  volume_.Reset(REXCVAR_GET(audio_volume));

  {
    // One allocation for every frame buffer, kept until the driver is
    // destroyed (see kPoolFrames in the header).
    std::lock_guard<std::mutex> guard(frames_mutex_);
    if (!pool_storage_) {
      pool_storage_ = std::make_unique<float[]>(static_cast<size_t>(kPoolFrames) *
                                                kMaxFrameSamples);
      queue_head_ = 0;
      queue_count_ = 0;
      front_offset_ = 0;
      unused_count_ = 0;
      for (uint32_t i = 0; i < kPoolFrames; ++i) {
        unused_[unused_count_++] = pool_storage_.get() + static_cast<size_t>(i) * kMaxFrameSamples;
      }
    }
  }

  {
    std::lock_guard<std::mutex> guard(lifecycle_mutex_);
    use_aaudio_ = OpenStream();
  }

  if (use_aaudio_) {
    REXAPU_INFO(
        "AndroidAudioDriver: AAudio LOW_LATENCY stream started ({} ch @ {} Hz)",
        device_channels_, kFrameFrequency);
    return true;
  }

  // No usable AAudio stream: keep the guest's audio init alive with a
  // high-priority, render-core-avoiding timer pacer (silent output) rather than
  // letting the semaphore go quiet and the guest tear its audio object down.
  REXAPU_WARN(
      "AndroidAudioDriver: AAudio unavailable; using fallback timer pacer (silent)");
  StartFallbackPacer();
  return true;
}

bool AndroidAudioDriver::OpenStream() {
  AAudioStreamBuilder* builder = nullptr;
  aaudio_result_t result = AAudio_createStreamBuilder(&builder);
  if (result != AAUDIO_OK || !builder) {
    REXAPU_ERROR("AAudio_createStreamBuilder failed: {}",
                 AAudio_convertResultToText(result));
    return false;
  }

  AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
  AAudioStreamBuilder_setSampleRate(builder, static_cast<int32_t>(kFrameFrequency));
  AAudioStreamBuilder_setChannelCount(builder, 2);
  AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
  AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
  AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_EXCLUSIVE);
  AAudioStreamBuilder_setDataCallback(builder, &AndroidAudioDriver::DataCallback, this);
  AAudioStreamBuilder_setErrorCallback(builder, &AndroidAudioDriver::ErrorCallback, this);

  result = AAudioStreamBuilder_openStream(builder, &stream_);
  if (result != AAUDIO_OK || !stream_) {
    // EXCLUSIVE is not always grantable; retry shared before giving up.
    if (stream_) {
      AAudioStream_close(stream_);
      stream_ = nullptr;
    }
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    result = AAudioStreamBuilder_openStream(builder, &stream_);
  }
  AAudioStreamBuilder_delete(builder);

  if (result != AAUDIO_OK || !stream_) {
    REXAPU_ERROR("AAudioStreamBuilder_openStream failed: {}",
                 AAudio_convertResultToText(result));
    stream_ = nullptr;
    return false;
  }

  device_channels_ = static_cast<uint8_t>(AAudioStream_getChannelCount(stream_));
  if (device_channels_ != 2 && device_channels_ != 6) {
    REXAPU_WARN("AAudio opened with {} channels (only 2/6 supported); closing",
                device_channels_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
    return false;
  }
  frame_samples_ = kChannelSamples * device_channels_;

  // Start the device buffer at a couple of bursts for low latency. With
  // audio_adaptive_buffer it grows from there if the device reports underruns
  // (see NoteCallback).
  const int32_t burst = AAudioStream_getFramesPerBurst(stream_);
  if (burst > 0) {
    AAudioStream_setBufferSizeInFrames(stream_, burst * 2);
  }

  // A fresh stream starts clean: nothing left over from a previous device
  // (which may have had a different channel count), no half-finished fade, and
  // buffer tuning from the beginning. No callback is running at this point --
  // the old stream is closed and this one has not been started.
  uint32_t dropped = 0;
  {
    std::lock_guard<std::mutex> guard(frames_mutex_);
    dropped = DropQueuedLocked();
  }
  fader_.Reset(device_channels_, kUnderrunFadeFrames);
  primed_ = false;
  pacer_.Reset();
  // Each dropped frame cost the guest a credit that playing it would have
  // returned. Hand them back, or the guest's cushion of queued frames stays
  // that much thinner after every change of output device.
  pacer_.OnDropped(dropped, [this] { semaphore_->Release(1, nullptr); });
  if (dropped > 0) {
    REXAPU_INFO("GEAUDIO stream: dropped {} queued frame(s) for the new stream", dropped);
  }
  last_cb_ns_ = 0;
  xruns_seen_ = 0;
  xrun_check_frames_ = 0;
  xruns_now_.store(0, std::memory_order_relaxed);
  cb_count_.store(0, std::memory_order_relaxed);
  cb_empty_.store(0, std::memory_order_relaxed);
  gap_frames_.store(0, std::memory_order_relaxed);
  queue_min_.store(UINT32_MAX, std::memory_order_relaxed);
  cb_gap_max_us_.store(0, std::memory_order_relaxed);
  cb_dur_max_us_.store(0, std::memory_order_relaxed);

  const bool exclusive = AAudioStream_getSharingMode(stream_) == AAUDIO_SHARING_MODE_EXCLUSIVE;
  const int32_t buffer_frames = AAudioStream_getBufferSizeInFrames(stream_);
  const int32_t buffer_capacity = AAudioStream_getBufferCapacityInFrames(stream_);
  burst_.store(burst, std::memory_order_relaxed);
  buffer_frames_.store(buffer_frames, std::memory_order_relaxed);
  buffer_capacity_.store(buffer_capacity, std::memory_order_relaxed);
  exclusive_.store(exclusive, std::memory_order_relaxed);
  REXAPU_INFO("GEAUDIO stream: share={} perf={} rate={} ch={} burst={} buf={} cap={}",
              exclusive ? "EXCLUSIVE" : "SHARED",
              PerformanceModeName(AAudioStream_getPerformanceMode(stream_)),
              AAudioStream_getSampleRate(stream_), device_channels_, burst, buffer_frames,
              buffer_capacity);

  result = AAudioStream_requestStart(stream_);
  if (result != AAUDIO_OK) {
    REXAPU_ERROR("AAudioStream_requestStart failed: {}",
                 AAudio_convertResultToText(result));
    AAudioStream_close(stream_);
    stream_ = nullptr;
    return false;
  }
  if (asleep_.load(std::memory_order_acquire)) {
    // Opened again after an error while the output was asleep: it stays so.
    AAudioStream_requestPause(stream_);
  }

  return true;
}

void AndroidAudioDriver::CloseStream() {
  if (stream_) {
    AAudioStream_requestStop(stream_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
  }
}

int32_t AndroidAudioDriver::DataCallback(AAudioStream* stream, void* user_data,
                                         void* audio_data, int32_t num_frames) {
  auto* self = static_cast<AndroidAudioDriver*>(user_data);
  const int64_t entered_ns = MonotonicNs();
  float* out = static_cast<float*>(audio_data);
  const size_t channels = self->device_channels_;
  const size_t need = static_cast<size_t>(num_frames) * channels;

  if (self->held_.load(std::memory_order_relaxed)) {
    // A paused game. Play silence (ramped down from the last frame played, and
    // ramped back in when sound returns), leave the queue exactly as it is and
    // give the guest no credit for these frames: it is then asked for no more
    // sound, so what is queued now is what plays first afterwards. This is not
    // a dropout, and is not counted as one.
    if (REXCVAR_GET(audio_underrun_fade)) {
      self->fader_.FillGap(out, static_cast<size_t>(num_frames));
    } else {
      std::memset(out, 0, need * sizeof(float));
    }
    uint32_t held_depth = 0;
    {
      std::unique_lock<std::mutex> guard(self->frames_mutex_);
      held_depth = self->queue_count_;
    }
    self->NoteCallback(stream, num_frames, held_depth, 0, entered_ns);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
  }

  size_t filled = 0;
  uint32_t queue_depth = 0;
  {
    std::unique_lock<std::mutex> guard(self->frames_mutex_);
    queue_depth = self->queue_count_;
    while (filled < need && self->queue_count_ > 0) {
      float* front = self->queued_[self->queue_head_];
      const size_t avail =
          self->front_offset_ < self->frame_samples_ ? self->frame_samples_ - self->front_offset_ : 0;
      const size_t take = std::min(avail, need - filled);
      std::memcpy(out + filled, front + self->front_offset_, take * sizeof(float));
      filled += take;
      self->front_offset_ += take;
      if (self->front_offset_ >= self->frame_samples_) {
        self->queue_head_ = (self->queue_head_ + 1) % kPoolFrames;
        --self->queue_count_;
        if (self->unused_count_ < kPoolFrames) {
          self->unused_[self->unused_count_++] = front;
        }
        self->front_offset_ = 0;
      }
    }
  }

  // Underrun (or startup): there is no audio for the rest of this buffer.
  const size_t filled_frames = channels ? filled / channels : 0;
  const size_t gap_frames = static_cast<size_t>(num_frames) - filled_frames;
  if (REXCVAR_GET(audio_underrun_fade)) {
    // Ramp to silence from the last frame played, and ramp back in when audio
    // returns, instead of a hard cut that is heard as a click.
    self->fader_.ProcessAudio(out, filled_frames);
    self->fader_.FillGap(out + filled, gap_frames);
  } else if (filled < need) {
    std::memset(out + filled, 0, (need - filled) * sizeof(float));
  }

  // Credit the guest one frame per kChannelSamples actually consumed by the
  // device. Clocked off the hardware, so it both paces and primes the guest.
  self->PaceFromConsumed(num_frames);

  if (filled_frames > 0) {
    self->primed_ = true;
  }
  self->NoteCallback(stream, num_frames, queue_depth, self->primed_ ? gap_frames : 0, entered_ns);

  return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void AndroidAudioDriver::NoteCallback(AAudioStream* stream, int32_t num_frames,
                                      uint32_t queue_depth, size_t gap_frames,
                                      int64_t entered_ns) {
  // Realtime thread: atomics and AAudio's callback-safe calls only. No
  // logging, no allocation, no locks.
  cb_count_.fetch_add(1, std::memory_order_relaxed);
  if (gap_frames > 0) {
    cb_empty_.fetch_add(1, std::memory_order_relaxed);
    gap_frames_.fetch_add(gap_frames, std::memory_order_relaxed);
  }
  StoreMin(queue_min_, queue_depth);
  if (forget_callback_gap_.load(std::memory_order_relaxed) &&
      forget_callback_gap_.exchange(false, std::memory_order_acq_rel)) {
    // The first callback after the output was asleep: that silence was asked
    // for, and is not the device calling late.
    last_cb_ns_ = 0;
  }
  if (last_cb_ns_ != 0 && entered_ns > last_cb_ns_) {
    StoreMax(cb_gap_max_us_, static_cast<uint32_t>(
                                 std::min<int64_t>((entered_ns - last_cb_ns_) / 1000, UINT32_MAX)));
  }
  last_cb_ns_ = entered_ns;

  // About ten times a second: has the device itself run dry since last time?
  // (This is separate from our own queue running empty, counted above.)
  xrun_check_frames_ += num_frames;
  if (xrun_check_frames_ >= static_cast<int32_t>(kFrameFrequency / 10)) {
    xrun_check_frames_ = 0;
    const bool adaptive = REXCVAR_GET(audio_adaptive_buffer);
    if (adaptive || REXCVAR_GET(audio_health_log)) {
      const int32_t xruns = AAudioStream_getXRunCount(stream);
      xruns_now_.store(xruns, std::memory_order_relaxed);
      if (adaptive) {
        const int32_t current = buffer_frames_.load(std::memory_order_relaxed);
        const int32_t next = NextDeviceBufferFrames(
            current, burst_.load(std::memory_order_relaxed),
            buffer_capacity_.load(std::memory_order_relaxed), xruns, xruns_seen_);
        if (next != current) {
          const int32_t applied = AAudioStream_setBufferSizeInFrames(stream, next);
          if (applied > 0) {
            buffer_frames_.store(applied, std::memory_order_relaxed);
          }
        }
      }
      xruns_seen_ = xruns;
    }
  }

  const int64_t left_ns = MonotonicNs();
  if (left_ns > entered_ns) {
    StoreMax(cb_dur_max_us_,
             static_cast<uint32_t>(std::min<int64_t>((left_ns - entered_ns) / 1000, UINT32_MAX)));
  }
}

void AndroidAudioDriver::MaybeLogHealth() {
  if (!REXCVAR_GET(audio_health_log)) {
    return;
  }
  const int64_t now_ns = MonotonicNs();
  if (last_health_ns_ == 0) {
    last_health_ns_ = now_ns;
    return;
  }
  if (now_ns - last_health_ns_ < kHealthPeriodNs) {
    return;
  }
  last_health_ns_ = now_ns;

  AudioHealthSnapshot snapshot;
  snapshot.callbacks = cb_count_.exchange(0, std::memory_order_relaxed);
  snapshot.empty_callbacks = cb_empty_.exchange(0, std::memory_order_relaxed);
  snapshot.gap_frames = gap_frames_.exchange(0, std::memory_order_relaxed);
  const uint32_t queue_min = queue_min_.exchange(UINT32_MAX, std::memory_order_relaxed);
  snapshot.queue_min = queue_min == UINT32_MAX ? 0 : queue_min;
  snapshot.callback_gap_max_us = cb_gap_max_us_.exchange(0, std::memory_order_relaxed);
  snapshot.callback_dur_max_us = cb_dur_max_us_.exchange(0, std::memory_order_relaxed);
  snapshot.xruns = xruns_now_.load(std::memory_order_relaxed);
  snapshot.buffer_frames = buffer_frames_.load(std::memory_order_relaxed);
  snapshot.buffer_capacity = buffer_capacity_.load(std::memory_order_relaxed);
  snapshot.burst = burst_.load(std::memory_order_relaxed);
  snapshot.exclusive = exclusive_.load(std::memory_order_relaxed);
  REXAPU_INFO("{}", FormatAudioHealthLine(snapshot, kFrameFrequency));

  const uint32_t exhausted = pool_exhausted_.exchange(0, std::memory_order_relaxed);
  if (exhausted > 0) {
    REXAPU_WARN("GEAUDIO pool exhausted n={} (frames dropped: no free buffer)", exhausted);
  }
}

uint32_t AndroidAudioDriver::DropQueuedLocked() {
  const uint32_t dropped = queue_count_;
  while (queue_count_ > 0) {
    float* frame = queued_[queue_head_];
    queue_head_ = (queue_head_ + 1) % kPoolFrames;
    --queue_count_;
    if (unused_count_ < kPoolFrames) {
      unused_[unused_count_++] = frame;
    }
  }
  queue_head_ = 0;
  front_offset_ = 0;
  return dropped;
}

void AndroidAudioDriver::SetHeld(bool held) {
  if (held_.exchange(held, std::memory_order_acq_rel) != held) {
    REXAPU_INFO("GEAUDIO output {}", held ? "held" : "released");
  }
}

void AndroidAudioDriver::SetAsleep(bool asleep) {
  std::lock_guard<std::mutex> guard(lifecycle_mutex_);
  if (asleep_.exchange(asleep, std::memory_order_acq_rel) == asleep) {
    return;
  }
  if (!stream_) {
    // No stream (the fallback pacer, or a restart under way): OpenStream()
    // leaves a new one paused or running to match.
    REXAPU_INFO("GEAUDIO output {} (no stream open)", asleep ? "asleep" : "awake");
    return;
  }
  if (asleep) {
    // The data callback stops being called; what the device has buffered
    // stays where it is. The output is held, so that is silence.
    const aaudio_result_t result = AAudioStream_requestPause(stream_);
    if (result == AAUDIO_OK) {
      REXAPU_INFO("GEAUDIO output asleep");
    } else {
      REXAPU_WARN("GEAUDIO output would not sleep: {}", AAudio_convertResultToText(result));
    }
    return;
  }
  forget_callback_gap_.store(true, std::memory_order_release);
  const aaudio_result_t result = AAudioStream_requestStart(stream_);
  if (result == AAUDIO_OK) {
    REXAPU_INFO("GEAUDIO output awake");
    return;
  }
  // Some devices give the output away while it is paused. Open it again.
  REXAPU_WARN("GEAUDIO output would not wake ({}): opening it again",
              AAudio_convertResultToText(result));
  CloseStream();
  if (running_.load() && OpenStream()) {
    REXAPU_INFO("GEAUDIO output awake (opened again)");
  } else {
    REXAPU_ERROR("GEAUDIO output could not be opened again; audio silent");
  }
}

void AndroidAudioDriver::PaceFromConsumed(int32_t frames_consumed) {
  // Release returns false when the buffer is already full (max reached);
  // that simply means "don't ask the guest for more right now" - ignore it.
  pacer_.OnConsumed(frames_consumed, [this] { semaphore_->Release(1, nullptr); });
}

void AndroidAudioDriver::ErrorCallback(AAudioStream* stream, void* user_data,
                                       int32_t error) {
  auto* self = static_cast<AndroidAudioDriver*>(user_data);
  REXAPU_WARN("AndroidAudioDriver: AAudio error {} ({})", error,
              AAudio_convertResultToText(error));

  if (!self->running_.load()) {
    return;
  }
  // Recover on a separate thread - AAudio forbids reopening from the error
  // callback thread. Only one restart in flight at a time.
  bool expected = false;
  if (!self->restarting_.compare_exchange_strong(expected, true)) {
    return;
  }

  std::lock_guard<std::mutex> guard(self->lifecycle_mutex_);
  if (self->restart_thread_.joinable()) {
    self->restart_thread_.join();
  }
  self->restart_thread_ = std::thread([self, stream]() {
    rex::thread::set_current_thread_name("AAudio Restart");
    std::lock_guard<std::mutex> g(self->lifecycle_mutex_);
    if (self->stream_ == stream) {
      AAudioStream_close(stream);
      self->stream_ = nullptr;
    }
    if (self->running_.load() && !self->stream_) {
      if (self->OpenStream()) {
        REXAPU_INFO("AndroidAudioDriver: AAudio stream restarted");
      } else {
        REXAPU_ERROR("AndroidAudioDriver: AAudio restart failed; audio silent");
      }
    }
    self->restarting_.store(false);
  });
}

void AndroidAudioDriver::StartFallbackPacer() {
  pacing_thread_ = std::thread([this]() {
    rex::thread::set_current_thread_name("Android Audio Pacer");

    // Best-effort: lift above the normal run queue and keep off the render core
    // (CPU 0) so even a degraded silent pacer does not fight the frame thread.
    // Both calls can fail without privileges; failures are intentionally ignored.
    struct sched_param sp {};
    sp.sched_priority = sched_get_priority_min(SCHED_FIFO) + 1;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);

    const long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu > 1) {
      cpu_set_t cpus;
      CPU_ZERO(&cpus);
      for (long c = 1; c < ncpu; ++c) {
        CPU_SET(c, &cpus);
      }
      // bionic has no pthread_setaffinity_np; sched_setaffinity(0, ...) targets
      // the calling thread.
      sched_setaffinity(0, sizeof(cpus), &cpus);
    }

    const auto period = std::chrono::microseconds(
        (static_cast<int64_t>(kChannelSamples) * 1000000) / kFrameFrequency);
    auto next = std::chrono::steady_clock::now();
    while (running_.load()) {
      next += period;
      std::this_thread::sleep_until(next);
      if (!running_.load()) {
        break;
      }
      semaphore_->Release(1, nullptr);
    }
  });
}

void AndroidAudioDriver::SubmitFrame(uint32_t frame_ptr) {
  // Fallback pacer path discards output (no stream to feed).
  if (!use_aaudio_) {
    return;
  }

  const auto input_frame = memory_->TranslateVirtual<float*>(frame_ptr);

  MaybeLogHealth();

  float* output_frame = nullptr;
  {
    std::unique_lock<std::mutex> guard(frames_mutex_);
    if (unused_count_ > 0) {
      output_frame = unused_[--unused_count_];
    }
  }
  if (!output_frame) {
    // Every buffer is queued or in use. The semaphore keeps the guest well
    // below the pool size, so this means something upstream is wrong; drop
    // the frame rather than allocate, and report it with the health line.
    pool_exhausted_.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  // Convert the guest's sequential big-endian 6-channel frame to the device's
  // interleaved little-endian layout off the realtime thread, so DataCallback
  // only has to memcpy.
  if (REXCVAR_GET(audio_mute)) {
    std::memset(output_frame, 0, frame_samples_ * sizeof(float));
  } else {
    switch (device_channels_) {
      case 2:
        conversion::sequential_6_BE_to_interleaved_2_LE(output_frame, input_frame,
                                                        kChannelSamples);
        break;
      case 6:
        conversion::sequential_6_BE_to_interleaved_6_LE(output_frame, input_frame,
                                                        kChannelSamples);
        break;
      default:
        std::memset(output_frame, 0, frame_samples_ * sizeof(float));
        break;
    }
    volume_.Apply(output_frame, kChannelSamples, device_channels_, REXCVAR_GET(audio_volume));
  }

  static uint32_t submit_count = 0;
  if (submit_count < 10) {
    REXAPU_DEBUG("AndroidAudioDriver::SubmitFrame: frame_ptr={:08X} queued_count={}",
                 frame_ptr, queue_count_ + 1);
    submit_count++;
  }

  {
    std::unique_lock<std::mutex> guard(frames_mutex_);
    if (queue_count_ < kPoolFrames) {
      queued_[(queue_head_ + queue_count_) % kPoolFrames] = output_frame;
      ++queue_count_;
    } else if (unused_count_ < kPoolFrames) {
      unused_[unused_count_++] = output_frame;  // cannot happen: fewer buffers than slots
    }
  }
}

void AndroidAudioDriver::Shutdown() {
  if (!running_.exchange(false)) {
    return;
  }

  // Tear the stream down. Holding lifecycle_mutex_ here blocks until any
  // in-flight restart releases it; the restart then observes running_==false.
  {
    std::lock_guard<std::mutex> guard(lifecycle_mutex_);
    CloseStream();
  }

  // Join outside the lock: a restart thread still finishing needs the lock.
  if (restart_thread_.joinable()) {
    restart_thread_.join();
  }
  if (pacing_thread_.joinable()) {
    pacing_thread_.join();
  }

  // The frame buffers themselves live until the driver is destroyed, so a
  // frame still being converted on the submit thread stays valid.
  std::lock_guard<std::mutex> guard(frames_mutex_);
  DropQueuedLocked();
}

}  // namespace rex::audio::android
