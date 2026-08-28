/**
 * @file        fault_diag.cpp
 * @brief       Write-watch fault diagnostics singleton
 */

#include <rex/system/fault_diag.h>

#include <rex/platform.h>

#if REX_PLATFORM_LINUX || REX_PLATFORM_ANDROID || REX_PLATFORM_MAC
#include <time.h>
#else
#include <chrono>
#endif

namespace rex::system {

FaultDiag& fault_diag() {
  // Zero-initialized static storage; no constructor ordering issues and no
  // destructor (the struct is all atomics/PODs), so it is safe to touch from
  // the SIGSEGV handler at any point in the process lifetime.
  static FaultDiag diag;
  return diag;
}

uint64_t fault_diag_now_ns() {
#if REX_PLATFORM_LINUX || REX_PLATFORM_ANDROID || REX_PLATFORM_MAC
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
#else
  return uint64_t(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
#endif
}

}  // namespace rex::system
