/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2022 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#pragma once

#include <chrono>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/platform.h>

REXCVAR_DECLARE(bool, clock_no_scaling);
REXCVAR_DECLARE(bool, clock_source_raw);

#if REX_ARCH_AMD64
// Raw clock source requires platform-specific implementation
// Disable for now - use platform clock functions instead
#define REX_CLOCK_RAW_AVAILABLE 0
#endif

namespace rex::chrono {

class Clock {
 public:
  // Host ticks-per-second. Generally QueryHostTickFrequency should be used.
  // Either from platform suplied time source or from hardware directly.
  static uint64_t host_tick_frequency_platform();
#if REX_CLOCK_RAW_AVAILABLE
  static uint64_t host_tick_frequency_raw();
#endif
  // Host tick count. Generally QueryHostTickCount() should be used.
  static uint64_t host_tick_count_platform();
#if REX_CLOCK_RAW_AVAILABLE
  static uint64_t host_tick_count_raw();
#endif

  // Queries the host tick frequency.
  static uint64_t QueryHostTickFrequency();
  // Queries the current host tick count.
  static uint64_t QueryHostTickCount();
  // Host time, in FILETIME format.
  static uint64_t QueryHostSystemTime();
  // Queries the milliseconds since the host began.
  static uint64_t QueryHostUptimeMillis();

  // Guest time scalar.
  static double guest_time_scalar();
  // Sets the guest time scalar, adjusting tick and wall clock speed.
  // Ex: 1x=normal, 2x=double speed, 1/2x=half speed.
  static void set_guest_time_scalar(double scalar);
  // Get the tick ration between host and guest including time scaling if set.
  static std::pair<uint64_t, uint64_t> guest_tick_ratio();
  // Guest ticks-per-second.
  static uint64_t guest_tick_frequency();
  // Sets the guest ticks-per-second.
  static void set_guest_tick_frequency(uint64_t frequency);
  // Time based used for the guest system time.
  static uint64_t guest_system_time_base();
  // Sets the guest time base, used for computing the system time.
  // By default this is the current system time.
  static void set_guest_system_time_base(uint64_t time_base);

  // Queries the current guest tick count, accounting for frequency adjustment
  // and scaling.
  static uint64_t QueryGuestTickCount();
  // Stops the guest tick count where it is (true), or lets it carry on from
  // that same tick (false). For a paused game: frames are timed off this
  // count, so time that passes while it is held is time the game never sees.
  // The guest's vertical-blank interrupt is paced off the same count and so
  // stops with it. Wall-clock queries (QueryGuestSystemTime) are not held.
  static void HoldGuestTicks(bool hold);
  // Puts the guest tick count back to an earlier value, held or not. For a
  // guest that is itself put back to an earlier moment (its memory replaced
  // with a copy taken then): its clock must read what it read at that moment.
  // Never moves the count forward.
  static void RewindGuestTicks(uint64_t guest_tick_count);
  static bool guest_ticks_held();
  // Returns when the guest tick count is not held: at once if it is not, and
  // otherwise as soon as it is let go, or after `at_most` if that comes
  // first. For a thread that paces itself by the count and has nothing to do
  // while it stands still.
  static void WaitWhileGuestTicksHeld(std::chrono::milliseconds at_most);
  // Queries the guest time, in FILETIME format, accounting for scaling.
  static uint64_t QueryGuestSystemTime();
  // Queries the milliseconds since the guest began, accounting for scaling.
  static uint32_t QueryGuestUptimeMillis();

  // Sets the system time of the guest.
  static void SetGuestSystemTime(uint64_t system_time);

  // Scales a time duration in milliseconds, from guest time.
  static uint32_t ScaleGuestDurationMillis(uint32_t guest_ms);
  // Scales a time duration in 100ns ticks like FILETIME, from guest time.
  static int64_t ScaleGuestDurationFileTime(int64_t guest_file_time);
  // Scales a time duration represented as a timeval, from guest time.
  static void ScaleGuestDurationTimeval(int32_t* tv_sec, int32_t* tv_usec);
};

}  // namespace rex::chrono
