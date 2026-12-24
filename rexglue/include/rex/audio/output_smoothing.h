/**
 * @file        output_smoothing.h
 * @brief       Small, allocation-free helpers for an audio output callback
 *
 * Everything here is safe to call from a real-time audio callback: no
 * allocation, no locks, no logging, no system calls. The one exception is
 * FormatAudioHealthLine, which builds a string and must be called from an
 * ordinary thread.
 *
 * @license     BSD 3-Clause License
 */

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace rex::audio {

/**
 * Removes the click at the edges of a dropout.
 *
 * When the mixer has nothing ready, an output callback normally writes zeros.
 * Jumping from the middle of a waveform straight to zero (and straight back
 * when audio resumes) is a step in the signal, which is heard as a click or
 * pop. This holds the last frame that was played and ramps it to silence over
 * a few milliseconds instead, then ramps the audio back in when it returns.
 *
 * Usage, per callback: ProcessAudio() on every span of real audio in the order
 * it is written to the device, FillGap() on every span that has to be invented.
 */
class UnderrunFader {
 public:
  /// Channels whose last value is remembered. Channels beyond this are still
  /// faded in, and get plain silence during a gap.
  static constexpr uint32_t kMaxChannels = 8;

  /// Back to "no gap, nothing played yet". Call when the stream (re)opens.
  /// `fade_frames` is the ramp length; 0 turns the ramps into hard cuts.
  void Reset(uint32_t channels, uint32_t fade_frames) {
    channels_ = channels;
    tracked_ = std::min(channels, kMaxChannels);
    fade_frames_ = fade_frames;
    gap_pos_ = 0;
    fade_in_pos_ = fade_frames;
    in_gap_ = false;
    for (float& v : last_) {
      v = 0.0f;
    }
  }

  /// Real audio, interleaved, modified in place: ramped in if it follows a gap.
  void ProcessAudio(float* interleaved, size_t frames) {
    if (channels_ == 0 || frames == 0) {
      return;
    }
    if (in_gap_) {
      in_gap_ = false;
      // Carry on from the level the gap had ramped down to, so a short gap does
      // not dip all the way to silence and back.
      fade_in_pos_ = fade_frames_ - gap_pos_;
      gap_pos_ = 0;
    }
    size_t frame = 0;
    while (fade_in_pos_ < fade_frames_ && frame < frames) {
      const float gain = static_cast<float>(fade_in_pos_ + 1) / static_cast<float>(fade_frames_);
      float* p = interleaved + frame * channels_;
      for (uint32_t c = 0; c < channels_; ++c) {
        p[c] *= gain;
      }
      ++fade_in_pos_;
      ++frame;
    }
    const float* tail = interleaved + (frames - 1) * channels_;
    for (uint32_t c = 0; c < tracked_; ++c) {
      last_[c] = tail[c];
    }
  }

  /// A span with no audio available: the last frame played, ramped to silence.
  void FillGap(float* interleaved, size_t frames) {
    if (channels_ == 0 || frames == 0) {
      return;
    }
    if (!in_gap_) {
      in_gap_ = true;
      // If audio was still ramping in, start the ramp down from that level.
      gap_pos_ = fade_frames_ - std::min(fade_in_pos_, fade_frames_);
      fade_in_pos_ = fade_frames_;
    }
    for (size_t frame = 0; frame < frames; ++frame) {
      float gain = 0.0f;
      if (gap_pos_ < fade_frames_) {
        gain = static_cast<float>(fade_frames_ - gap_pos_ - 1) / static_cast<float>(fade_frames_);
        ++gap_pos_;
      }
      float* p = interleaved + frame * channels_;
      for (uint32_t c = 0; c < tracked_; ++c) {
        p[c] = last_[c] * gain;
      }
      for (uint32_t c = tracked_; c < channels_; ++c) {
        p[c] = 0.0f;
      }
    }
  }

  bool in_gap() const { return in_gap_; }

 private:
  uint32_t channels_ = 0;
  uint32_t tracked_ = 0;
  uint32_t fade_frames_ = 0;
  uint32_t gap_pos_ = 0;      // frames of ramp-down already written
  uint32_t fade_in_pos_ = 0;  // frames of ramp-in already applied; == fade_frames_ when done
  bool in_gap_ = false;
  float last_[kMaxChannels] = {};
};

/**
 * The device buffer size to use next, in frames.
 *
 * A device underrun ("xrun") means the buffer between the app and the speaker
 * ran dry. Each time the device reports new ones, give it one more burst of
 * slack, up to what the device allows. It never shrinks: a size that glitched
 * once will glitch again. `capacity` <= 0 means the limit is not known.
 */
inline int32_t NextDeviceBufferFrames(int32_t current, int32_t burst, int32_t capacity,
                                      int32_t xruns_now, int32_t xruns_seen) {
  if (burst <= 0 || xruns_now <= xruns_seen) {
    return current;
  }
  int64_t next = static_cast<int64_t>(current) + burst;
  if (capacity > 0 && next > capacity) {
    next = capacity;
  }
  if (next <= current || next > INT32_MAX) {
    return current;
  }
  return static_cast<int32_t>(next);
}

/// What an output driver measured since its last report.
/// Guest pacing. The guest may submit one frame per credit, and the driver
/// gives a credit back for every `frames_per_credit` device frames played. The
/// credits still free plus the frames waiting to be played therefore stay equal
/// to the cushion the guest was registered with -- provided a frame that is
/// thrown away unplayed gives its credit back as well.
///
/// Not thread-safe: OnConsumed runs on the device callback, Reset and OnDropped
/// only while no callback is running (a stream being reopened).
class FramePacer {
 public:
  explicit FramePacer(uint32_t frames_per_credit) : frames_per_credit_(frames_per_credit) {}

  /// A new stream starts with no part-played frame.
  void Reset() { accumulator_ = 0; }

  /// Device frames just played, sound or silence. Calls `release_one` once per
  /// whole guest frame's worth; a remainder is carried to the next call.
  template <typename ReleaseOne>
  void OnConsumed(int32_t device_frames, ReleaseOne&& release_one) {
    if (frames_per_credit_ <= 0 || device_frames <= 0) {
      return;
    }
    accumulator_ += device_frames;
    while (accumulator_ >= frames_per_credit_) {
      accumulator_ -= frames_per_credit_;
      release_one();
    }
  }

  /// Queued frames thrown away unplayed. Calls `release_one` once per frame:
  /// the pacing semaphore refuses a release that would pass its maximum, so
  /// the credits go back one at a time.
  template <typename ReleaseOne>
  void OnDropped(uint32_t frames, ReleaseOne&& release_one) {
    for (uint32_t i = 0; i < frames; ++i) {
      release_one();
    }
  }

 private:
  int64_t frames_per_credit_;
  int64_t accumulator_ = 0;
};

/**
 * The gain for an overall volume given in percent, 0 to 100.
 *
 * The square of the fraction: equal steps of a slider then sound like roughly
 * equal steps of loudness, which a straight line does not.
 */
inline float VolumeGain(int32_t percent) {
  const float fraction = static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f;
  return fraction * fraction;
}

/**
 * Applies the overall volume to blocks of interleaved samples.
 *
 * A change of volume is spread evenly across one block. Landing it on a
 * single sample would be a step in the signal, heard as a click.
 */
class VolumeRamp {
 public:
  /// Settle at a level, with no ramp (start of playback).
  void Reset(int32_t percent = 100) { gain_ = VolumeGain(percent); }

  void Apply(float* interleaved, size_t frames, uint32_t channels, int32_t percent) {
    if (frames == 0 || channels == 0) {
      return;
    }
    const float target = VolumeGain(percent);
    if (gain_ == 1.0f && target == 1.0f) {
      return;  // full volume: leave the samples exactly as they are
    }
    const float from = gain_;
    const float step = frames > 1 ? (target - from) / static_cast<float>(frames - 1) : 0.0f;
    for (size_t frame = 0; frame < frames; ++frame) {
      const float gain = frame + 1 == frames ? target : from + step * static_cast<float>(frame);
      float* samples = interleaved + frame * channels;
      for (uint32_t channel = 0; channel < channels; ++channel) {
        samples[channel] *= gain;
      }
    }
    gain_ = target;
  }

 private:
  float gain_ = 1.0f;
};

struct AudioHealthSnapshot {
  uint64_t callbacks = 0;            ///< output callbacks
  uint64_t empty_callbacks = 0;      ///< callbacks that had to invent at least one frame
  uint64_t gap_frames = 0;           ///< frames invented (audible dropout, in frames)
  uint32_t queue_min = 0;            ///< fewest mixer frames queued at the start of a callback
  uint32_t callback_gap_max_us = 0;  ///< longest wait between two callbacks
  uint32_t callback_dur_max_us = 0;  ///< longest time spent inside one callback
  int32_t xruns = 0;                 ///< device underruns since the stream opened
  int32_t buffer_frames = 0;         ///< device buffer size in use
  int32_t buffer_capacity = 0;       ///< largest device buffer size allowed
  int32_t burst = 0;                 ///< frames the device asks for per callback
  bool exclusive = false;            ///< true if the app has the device to itself
};

/// One log line for a snapshot. Not for the audio callback: it allocates.
inline std::string FormatAudioHealthLine(const AudioHealthSnapshot& s, uint32_t sample_rate) {
  const uint64_t gap_ms = sample_rate ? s.gap_frames * 1000 / sample_rate : 0;
  std::string line = "GEAUDIO health: cb=" + std::to_string(s.callbacks);
  line += " empty=" + std::to_string(s.empty_callbacks);
  line += " gap_ms=" + std::to_string(gap_ms);
  line += " qmin=" + std::to_string(s.queue_min);
  line += " cbgap_max_ms=" + std::to_string(s.callback_gap_max_us / 1000) + "." +
          std::to_string((s.callback_gap_max_us % 1000) / 100);
  line += " cbdur_max_us=" + std::to_string(s.callback_dur_max_us);
  line += " xruns=" + std::to_string(s.xruns);
  line += " buf=" + std::to_string(s.buffer_frames) + "/" + std::to_string(s.buffer_capacity);
  line += " burst=" + std::to_string(s.burst);
  line += s.exclusive ? " share=EXCLUSIVE" : " share=SHARED";
  return line;
}

}  // namespace rex::audio
