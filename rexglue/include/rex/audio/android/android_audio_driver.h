/**
 ******************************************************************************
 * ReXGlue runtime - Android audio backend                                    *
 ******************************************************************************
 *
 * Native Android audio driver. Unlike the SDL backend (which requires the
 * Java SDLActivity to register its audio subsystem and therefore cannot
 * initialize under our bare NativeActivity), this driver has no SDL or JNI
 * dependency.
 *
 * It opens a real AAudio output stream in LOW_LATENCY / EXCLUSIVE mode and
 * drives the guest from AAudio's data callback, which the platform runs on a
 * high-priority FAST audio thread off the game's cores. The callback both
 * fills the device buffer with submitted guest audio and releases the client
 * semaphore at the hardware consumption rate, replacing the old normal-priority
 * `sleep_until` pacing thread (which jittered under scheduler load, competed
 * with the render thread for cores, and produced no sound).
 *
 * If the AAudio stream cannot be opened (very old device / driver), the driver
 * falls back to a high-priority, render-core-avoiding timer pacer so the guest
 * still runs (silently) instead of stalling its audio init.
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

#include <rex/audio/audio_driver.h>
#include <rex/audio/output_smoothing.h>
#include <rex/thread.h>

// Mirror AAudio.h's opaque-handle typedef so this header needs no NDK include.
// Must match <aaudio/AAudio.h> exactly (it is `typedef struct ... AAudioStream`),
// otherwise the two declarations conflict when both are included.
struct AAudioStreamStruct;
typedef struct AAudioStreamStruct AAudioStream;

namespace rex::audio::android {

class AndroidAudioDriver : public AudioDriver {
 public:
  AndroidAudioDriver(memory::Memory* memory, rex::thread::Semaphore* semaphore);
  ~AndroidAudioDriver() override;

  bool Initialize();
  void SubmitFrame(uint32_t frame_ptr) override;
  void SetHeld(bool held) override;
  void SetAsleep(bool asleep) override;
  void Shutdown();

 private:
  // Xbox audio frames are 256 samples per channel at 48 kHz. The guest submits
  // 6 sequential big-endian channels per frame.
  static constexpr uint32_t kChannelSamples = 256;
  static constexpr uint32_t kFrameFrequency = 48000;
  static constexpr uint32_t kGuestChannels = 6;
  // Frame buffers in the pool are always allocated at the 6-channel maximum so
  // a device channel-count change on an AAudio restart can never overflow a
  // buffer sized for the previous (smaller) layout.
  static constexpr uint32_t kMaxFrameSamples = kChannelSamples * kGuestChannels;

  bool OpenStream();
  void CloseStream();
  void StartFallbackPacer();

  // Returns every queued frame to the unused list (frames_mutex_ must be held).
  // Returns how many frames were thrown away.
  uint32_t DropQueuedLocked();

  // Realtime-safe bookkeeping at the end of each data callback: health
  // counters, and the device-underrun check that grows the device buffer.
  void NoteCallback(AAudioStream* stream, int32_t num_frames, uint32_t queue_depth,
                    size_t gap_frames, int64_t entered_ns);

  // Prints the GEAUDIO health line at most every 10 s. Submit thread only.
  void MaybeLogHealth();

  // Releases the client semaphore once per kChannelSamples of output consumed
  // by the device, clocked off the AAudio callback instead of a sleep timer.
  // Bounded by the semaphore's max; surplus releases are silently dropped.
  void PaceFromConsumed(int32_t frames_consumed);

  // AAudio C callbacks.
  static int32_t DataCallback(AAudioStream* stream, void* user_data, void* audio_data,
                              int32_t num_frames);
  static void ErrorCallback(AAudioStream* stream, void* user_data, int32_t error);

  rex::thread::Semaphore* semaphore_ = nullptr;

  AAudioStream* stream_ = nullptr;
  // Channels the device actually opened with (2 for handhelds, occasionally 6).
  uint8_t device_channels_ = 2;
  // Interleaved float samples per output frame (kChannelSamples * device_channels_).
  uint32_t frame_samples_ = kChannelSamples * 2;

  // Frame FIFO converted to the device layout on the (non-realtime) submit
  // thread, drained by the realtime callback. front_offset_ tracks partial
  // consumption of the head frame when AAudio's burst size is not a multiple
  // of kChannelSamples. Everything down to front_offset_ is guarded by
  // frames_mutex_.
  //
  // The frame buffers come from one block allocated in Initialize(), so
  // neither the submit path nor the callback allocates while holding the lock
  // the realtime thread waits on. 64 is the most the client semaphore lets the
  // guest queue; the rest covers frames being converted. Each buffer is always
  // in exactly one place: queued, unused, or held by SubmitFrame.
  static constexpr uint32_t kPoolFrames = 72;
  std::mutex frames_mutex_;
  std::unique_ptr<float[]> pool_storage_;
  float* queued_[kPoolFrames] = {};  // ring, oldest at queue_head_
  uint32_t queue_head_ = 0;
  uint32_t queue_count_ = 0;
  float* unused_[kPoolFrames] = {};  // stack
  uint32_t unused_count_ = 0;
  size_t front_offset_ = 0;

  // Softens the edges of a dropout. Touched only from the realtime callback,
  // and from OpenStream() before the stream starts.
  UnderrunFader fader_;
  // A paused game (SetHeld). Read by the realtime callback.
  std::atomic<bool> held_{false};
  // The stream is paused, or is to be once it is open (SetAsleep).
  std::atomic<bool> asleep_{false};
  // Set when the stream is woken: the callback then does not count the time
  // it was asleep as the device having called late.
  std::atomic<bool> forget_callback_gap_{false};
  // Overall volume (audio_volume). Touched only where frames are converted,
  // on the guest audio thread, and from Initialize() before any arrive.
  VolumeRamp volume_;
  // False until the first real audio reaches the device after a stream opens,
  // so the silence before the game starts making sound is not counted as a
  // dropout. Callback only.
  bool primed_ = false;

  // Stream facts, set in OpenStream().
  std::atomic<int32_t> burst_{0};
  std::atomic<int32_t> buffer_capacity_{0};
  std::atomic<int32_t> buffer_frames_{0};
  std::atomic<bool> exclusive_{false};

  // Device underruns: last count read (for the health line) and the count
  // already acted on (callback only).
  std::atomic<int32_t> xruns_now_{0};
  int32_t xruns_seen_ = 0;
  int32_t xrun_check_frames_ = 0;

  // Health counters: written by the callback, read and reset by the submit
  // thread every 10 s.
  std::atomic<uint64_t> cb_count_{0};
  std::atomic<uint64_t> cb_empty_{0};
  std::atomic<uint64_t> gap_frames_{0};
  std::atomic<uint32_t> queue_min_{UINT32_MAX};
  std::atomic<uint32_t> cb_gap_max_us_{0};
  std::atomic<uint32_t> cb_dur_max_us_{0};
  std::atomic<uint32_t> pool_exhausted_{0};
  int64_t last_cb_ns_ = 0;      // callback only
  int64_t last_health_ns_ = 0;  // submit thread only

  // Credits the guest for device frames played, and for queued frames thrown
  // away unplayed. OnConsumed is called only from the realtime callback, the
  // rest only while no callback runs; no lock needed.
  FramePacer pacer_{kChannelSamples};

  // Fallback timer pacer (used only when AAudio fails to open).
  std::thread pacing_thread_;
  std::atomic<bool> running_{false};
  bool use_aaudio_ = false;

  // Serializes stream open/close/restart so the error-callback recovery path
  // never races Shutdown over stream_. The realtime DataCallback never touches
  // stream_, so it is unaffected by this lock.
  std::mutex lifecycle_mutex_;
  std::thread restart_thread_;
  // Guards a single in-flight restart kicked off from the error callback.
  std::atomic<bool> restarting_{false};
};

}  // namespace rex::audio::android
