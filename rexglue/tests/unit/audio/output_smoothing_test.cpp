/**
 * @file        output_smoothing_test.cpp
 * @brief       Unit tests for the audio output smoothing helpers
 *
 * @license     BSD 3-Clause License
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <rex/audio/output_smoothing.h>

using rex::audio::AudioHealthSnapshot;
using rex::audio::FormatAudioHealthLine;
using rex::audio::FramePacer;
using rex::audio::NextDeviceBufferFrames;
using rex::audio::UnderrunFader;
using rex::audio::VolumeGain;
using rex::audio::VolumeRamp;

namespace {
// Stereo frames whose last frame is L=1.0, R=-1.0.
std::vector<float> StereoEndingAtFullScale() {
  return {0.1f, -0.1f, 0.5f, -0.5f, 1.0f, -1.0f};
}
}  // namespace

TEST_CASE("fader leaves audio untouched when there was no gap", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(2, 4);
  std::vector<float> audio(16, 0.5f);
  const std::vector<float> original = audio;
  fader.ProcessAudio(audio.data(), 8);
  REQUIRE(audio == original);
  REQUIRE_FALSE(fader.in_gap());
}

TEST_CASE("fader fills a gap from the last frame down to silence", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(2, 4);
  auto audio = StereoEndingAtFullScale();
  fader.ProcessAudio(audio.data(), 3);

  std::vector<float> gap(12, 9.0f);
  fader.FillGap(gap.data(), 6);
  const std::vector<float> expected = {0.75f, -0.75f, 0.5f, -0.5f, 0.25f, -0.25f,
                                       0.0f,  0.0f,   0.0f, 0.0f,  0.0f,  0.0f};
  REQUIRE(gap == expected);
  REQUIRE(fader.in_gap());
}

TEST_CASE("fader continues a gap across two calls", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(2, 4);
  auto audio = StereoEndingAtFullScale();
  fader.ProcessAudio(audio.data(), 3);

  std::vector<float> gap(12, 9.0f);
  fader.FillGap(gap.data(), 2);
  fader.FillGap(gap.data() + 4, 4);
  const std::vector<float> expected = {0.75f, -0.75f, 0.5f, -0.5f, 0.25f, -0.25f,
                                       0.0f,  0.0f,   0.0f, 0.0f,  0.0f,  0.0f};
  REQUIRE(gap == expected);
}

TEST_CASE("fader fades back in after a gap", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(1, 4);
  std::vector<float> gap(8, 9.0f);
  fader.FillGap(gap.data(), 8);  // long enough to reach silence

  std::vector<float> audio(6, 1.0f);
  fader.ProcessAudio(audio.data(), 6);
  const std::vector<float> expected = {0.25f, 0.5f, 0.75f, 1.0f, 1.0f, 1.0f};
  REQUIRE(audio == expected);
  REQUIRE_FALSE(fader.in_gap());

  // The fade-in is over: later audio passes through untouched.
  std::vector<float> more(4, 1.0f);
  fader.ProcessAudio(more.data(), 4);
  REQUIRE(more == std::vector<float>(4, 1.0f));
}

TEST_CASE("fader fade-in spans two calls", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(1, 4);
  std::vector<float> gap(8, 9.0f);
  fader.FillGap(gap.data(), 8);

  std::vector<float> audio(6, 1.0f);
  fader.ProcessAudio(audio.data(), 2);
  fader.ProcessAudio(audio.data() + 2, 4);
  const std::vector<float> expected = {0.25f, 0.5f, 0.75f, 1.0f, 1.0f, 1.0f};
  REQUIRE(audio == expected);
}

TEST_CASE("fader resumes near the level a short gap had reached", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(1, 4);
  std::vector<float> audio = {1.0f};
  fader.ProcessAudio(audio.data(), 1);
  std::vector<float> gap(1, 9.0f);
  fader.FillGap(gap.data(), 1);  // one frame: level has only dropped to 0.75
  REQUIRE(gap[0] == 0.75f);

  std::vector<float> next(3, 1.0f);
  fader.ProcessAudio(next.data(), 3);
  // No dip back towards silence: it carries on from where the gap left off.
  REQUIRE(next == std::vector<float>(3, 1.0f));
}

TEST_CASE("fader Reset clears gap state and handles 6 channels", "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(2, 4);
  std::vector<float> gap(4, 9.0f);
  fader.FillGap(gap.data(), 2);
  REQUIRE(fader.in_gap());

  fader.Reset(6, 4);
  REQUIRE_FALSE(fader.in_gap());

  std::vector<float> audio(12, 0.5f);
  fader.ProcessAudio(audio.data(), 2);
  REQUIRE(audio == std::vector<float>(12, 0.5f));  // no fade-in left over from before Reset

  // Two frames of six channels, with a guard value after them.
  std::vector<float> out(13, 9.0f);
  fader.FillGap(out.data(), 2);
  for (size_t i = 0; i < 6; ++i) {
    REQUIRE(out[i] == 0.5f * 0.75f);
  }
  for (size_t i = 6; i < 12; ++i) {
    REQUIRE(out[i] == 0.5f * 0.5f);
  }
  REQUIRE(out[12] == 9.0f);
}

TEST_CASE("fader writes silence to channels beyond the ones it tracks", "[audio][smoothing]") {
  const uint32_t channels = UnderrunFader::kMaxChannels + 2;
  UnderrunFader fader;
  fader.Reset(channels, 4);
  std::vector<float> audio(channels, 1.0f);
  fader.ProcessAudio(audio.data(), 1);

  std::vector<float> out(channels + 1, 9.0f);
  fader.FillGap(out.data(), 1);
  for (uint32_t c = 0; c < UnderrunFader::kMaxChannels; ++c) {
    REQUIRE(out[c] == 0.75f);
  }
  REQUIRE(out[UnderrunFader::kMaxChannels] == 0.0f);
  REQUIRE(out[UnderrunFader::kMaxChannels + 1] == 0.0f);
  REQUIRE(out[channels] == 9.0f);
}

TEST_CASE("fader with zero fade length cuts to silence without dividing by zero",
          "[audio][smoothing]") {
  UnderrunFader fader;
  fader.Reset(2, 0);
  auto audio = StereoEndingAtFullScale();
  fader.ProcessAudio(audio.data(), 3);

  std::vector<float> gap(4, 9.0f);
  fader.FillGap(gap.data(), 2);
  REQUIRE(gap == std::vector<float>(4, 0.0f));

  std::vector<float> next(4, 1.0f);
  fader.ProcessAudio(next.data(), 2);
  REQUIRE(next == std::vector<float>(4, 1.0f));
}

TEST_CASE("fader does nothing before Reset or with empty input", "[audio][smoothing]") {
  UnderrunFader fader;
  std::vector<float> buf(4, 9.0f);
  fader.ProcessAudio(buf.data(), 2);
  fader.FillGap(buf.data(), 2);
  REQUIRE(buf == std::vector<float>(4, 9.0f));

  fader.Reset(2, 4);
  fader.FillGap(buf.data(), 0);
  REQUIRE_FALSE(fader.in_gap());
  REQUIRE(buf == std::vector<float>(4, 9.0f));
}

TEST_CASE("buffer grows by one burst per new xrun and stops at capacity", "[audio][smoothing]") {
  REQUIRE(NextDeviceBufferFrames(384, 192, 1920, 0, 0) == 384);
  REQUIRE(NextDeviceBufferFrames(384, 192, 1920, 1, 0) == 576);
  REQUIRE(NextDeviceBufferFrames(384, 192, 1920, 3, 0) == 576);  // one step per check
  REQUIRE(NextDeviceBufferFrames(1824, 192, 1920, 5, 4) == 1920);
  REQUIRE(NextDeviceBufferFrames(1920, 192, 1920, 6, 5) == 1920);
  REQUIRE(NextDeviceBufferFrames(384, 0, 1920, 1, 0) == 384);    // unknown burst: leave alone
  REQUIRE(NextDeviceBufferFrames(384, 192, 0, 1, 0) == 576);     // unknown capacity: no cap
  REQUIRE(NextDeviceBufferFrames(384, 192, 1920, 2, 5) == 384);  // counter went backwards
}

TEST_CASE("health line format is stable", "[audio][smoothing]") {
  AudioHealthSnapshot s;
  s.callbacks = 1875;
  s.empty_callbacks = 3;
  s.gap_frames = 768;
  s.queue_min = 0;
  s.callback_gap_max_us = 11240;
  s.callback_dur_max_us = 340;
  s.xruns = 1;
  s.buffer_frames = 384;
  s.buffer_capacity = 1920;
  s.burst = 192;
  s.exclusive = true;
  REQUIRE(FormatAudioHealthLine(s, 48000) ==
          "GEAUDIO health: cb=1875 empty=3 gap_ms=16 qmin=0 cbgap_max_ms=11.2 "
          "cbdur_max_us=340 xruns=1 buf=384/1920 burst=192 share=EXCLUSIVE");

  s.exclusive = false;
  s.callback_gap_max_us = 5000;
  REQUIRE(FormatAudioHealthLine(s, 0) ==
          "GEAUDIO health: cb=1875 empty=3 gap_ms=0 qmin=0 cbgap_max_ms=5.0 "
          "cbdur_max_us=340 xruns=1 buf=384/1920 burst=192 share=SHARED");
}

TEST_CASE("pacer: one credit per guest frame of device frames played", "[smoothing]") {
  FramePacer pacer(256);
  int credits = 0;
  auto give = [&] { ++credits; };

  pacer.OnConsumed(255, give);
  CHECK(credits == 0);
  pacer.OnConsumed(1, give);  // the part-played frame is carried over
  CHECK(credits == 1);
  pacer.OnConsumed(96 * 8, give);  // 768 device frames = three guest frames
  CHECK(credits == 4);
}

TEST_CASE("pacer: a new stream forgets a part-played frame", "[smoothing]") {
  FramePacer pacer(256);
  int credits = 0;
  auto give = [&] { ++credits; };

  pacer.OnConsumed(200, give);
  pacer.Reset();
  pacer.OnConsumed(200, give);
  CHECK(credits == 0);
  pacer.OnConsumed(56, give);
  CHECK(credits == 1);
}

TEST_CASE("pacer: frames thrown away unplayed give their credits back", "[smoothing]") {
  // The guest was registered with a cushion of 8 frames: at any moment the
  // credits it may still spend plus the frames waiting to be played add up to
  // 8. Here 3 credits are free and 5 frames are queued when the output device
  // changes and the queue is thrown away.
  FramePacer pacer(256);
  int credits = 3;
  uint32_t queued = 5;
  auto give = [&] { ++credits; };

  pacer.OnDropped(queued, give);
  queued = 0;
  CHECK(credits + static_cast<int>(queued) == 8);

  // The guest refills, the device plays: the cushion is the same size as
  // before the change, and no callback finds the queue empty.
  int empty_callbacks = 0;
  for (int tick = 0; tick < 200; ++tick) {
    while (credits > 0) {  // guest submits whenever it may
      --credits;
      ++queued;
    }
    if (queued > 0) {  // device plays one guest frame
      --queued;
    } else {
      ++empty_callbacks;
    }
    pacer.OnConsumed(256, give);
    CHECK(credits + static_cast<int>(queued) == 8);
  }
  CHECK(empty_callbacks == 0);
}

TEST_CASE("pacer: nothing dropped gives nothing back", "[smoothing]") {
  FramePacer pacer(256);
  int credits = 0;
  pacer.OnDropped(0, [&] { ++credits; });
  CHECK(credits == 0);
}

TEST_CASE("pacer: without a frame size no credit is ever given", "[smoothing]") {
  FramePacer pacer(0);
  int credits = 0;
  pacer.OnConsumed(100000, [&] { ++credits; });
  CHECK(credits == 0);
}

TEST_CASE("volume: gain follows the square of the percentage", "[smoothing]") {
  CHECK(VolumeGain(100) == 1.0f);
  CHECK(VolumeGain(50) == Catch::Approx(0.25f));
  CHECK(VolumeGain(0) == 0.0f);
  CHECK(VolumeGain(-5) == 0.0f);   // clamped
  CHECK(VolumeGain(250) == 1.0f);  // clamped
}

TEST_CASE("volume: 100 percent leaves the samples untouched", "[smoothing]") {
  VolumeRamp v;
  std::vector<float> s = {0.5f, -0.25f, 1.0f, -1.0f};
  v.Apply(s.data(), 2, 2, 100);
  CHECK(s == std::vector<float>{0.5f, -0.25f, 1.0f, -1.0f});
}

TEST_CASE("volume: a change is ramped across one block, then holds", "[smoothing]") {
  VolumeRamp v;
  std::vector<float> a(256 * 2, 1.0f);
  v.Apply(a.data(), 256, 2, 0);                              // 100 -> 0
  CHECK(a[0] == Catch::Approx(1.0f).margin(0.01));           // starts at the old level
  CHECK(a[255 * 2] == Catch::Approx(0.0f).margin(0.01));     // ends at the new level
  bool falls = true, even = true, same = true;
  for (size_t f = 1; f < 256; ++f) {
    falls = falls && a[f * 2] <= a[(f - 1) * 2];                           // never rises
    even = even && a[(f - 1) * 2] - a[f * 2] <= 1.0f / 255 + 1e-4f;        // no step above an even share
    same = same && a[f * 2] == a[f * 2 + 1];                               // every channel, same gain
  }
  CHECK(falls);
  CHECK(even);
  CHECK(same);
  std::vector<float> b(64 * 2, 1.0f);
  v.Apply(b.data(), 64, 2, 0);
  CHECK(std::all_of(b.begin(), b.end(), [](float x) { return x == 0.0f; }));
}

TEST_CASE("volume: reset returns to a settled level", "[smoothing]") {
  VolumeRamp v;
  std::vector<float> a(8 * 2, 1.0f);
  v.Apply(a.data(), 8, 2, 0);
  v.Reset(100);
  std::vector<float> b = {0.5f, 0.5f};
  v.Apply(b.data(), 1, 2, 100);
  CHECK(b == std::vector<float>{0.5f, 0.5f});
}
