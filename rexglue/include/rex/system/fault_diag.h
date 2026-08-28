/**
 * @file        fault_diag.h
 * @brief       Async-signal-safe diagnostics for the write-watch fault path
 *
 * Counters and a fixed-size event ring recording every decision the
 * write-watch fault machinery makes (MMIOHandler::ExceptionCallback,
 * Memory::AccessViolationCallback, PhysicalHeap::TriggerCallbacks /
 * EnableAccessCallbacks / Protect). Built to diagnose an infinite
 * SIGSEGV loop observed on Android: a write to a watched page reported
 * "handled" without the page ever becoming writable again.
 *
 * Everything here is safe to touch from the SIGSEGV handler: relaxed
 * atomics and plain stores into pre-allocated slots - no locks, no
 * allocation, no formatting. Readers (the game's watchdog / frame loop)
 * tolerate torn ring records; the counters are exact.
 */

#pragma once

#include <atomic>
#include <cstdint>

namespace rex::system {

// Where in the fault path a ring record was emitted.
enum class FaultDiagPath : uint8_t {
  kNone = 0,
  // MMIOHandler::ExceptionCallback !range block
  kEarlyAbort = 1,           // shadow said page already accessible -> handled, touched nothing
  kCallbackHandled = 2,      // access_violation_callback_ returned true
  kCallbackUnhandled = 3,    // access_violation_callback_ returned false -> real fault
  // Memory::AccessViolationCallback
  kRecovered = 4,            // recovery path restored write access
  kRecoveryFatal = 5,        // recovery could not restore -> unhandled fault
  kRecoveryProtectLied = 6,  // recovery Protect "succeeded" but kernel truth still not writable
  // PhysicalHeap::TriggerCallbacks
  kUnprotectVeto = 7,        // watched page left protected: current_protect != kReadWrite
  kAnyWatchedFalse = 8,      // no watched page in range -> TriggerCallbacks returned false
  // Arm-side (normal thread context)
  kRearmAfterFault = 9,      // EnableAccessCallbacks re-armed the last-faulted page within 5ms
  kProtectROWatched = 10,    // PhysicalHeap::Protect made watched pages non-writable, bits stay
  // Failsafe
  kFailsafeFired = 11,       // consecutive-fault limit hit -> hard unprotect
  kShadowDisagree = 12,      // shadow protection != kernel truth on the faulting page
};

struct FaultDiagRecord {
  uint64_t timestamp_ns;     // CLOCK_MONOTONIC
  uint64_t host_addr;        // faulting / affected host address
  uint64_t pc;               // guest thread PC at fault (0 if n/a)
  uint64_t fault_seq;        // ww_faults_total at record time
  uint32_t guest_vaddr;      // guest virtual address (0 if n/a)
  uint32_t heap_base;        // owning heap base (identifies the alias view)
  uint32_t guest_page;       // page_table_ index the decision used
  uint8_t path;              // FaultDiagPath
  uint8_t current_protect;   // raw page_table_[guest_page].current_protect
  uint8_t page_state;        // raw page_table_[guest_page].state
  uint8_t detail;            // path-specific: PageAccess, veto flag, etc.
};
static_assert(sizeof(FaultDiagRecord) == 48, "keep ring records small and fixed");

struct FaultDiag {
  static constexpr uint32_t kRingSize = 128;  // power of two
  static constexpr uint64_t kFailsafeThreshold = 64;

  // --- counters (relaxed atomics, exact) ---
  std::atomic<uint64_t> ww_faults_total{0};        // write-watch faults seen (!range block)
  std::atomic<uint64_t> early_abort_hits{0};       // shadow says accessible -> abort
  std::atomic<uint64_t> cb_handled{0};             // violation callback returned true
  std::atomic<uint64_t> cb_unhandled{0};           // violation callback returned false
  std::atomic<uint64_t> recovered{0};              // recovery path unprotected
  std::atomic<uint64_t> recovery_fatal{0};         // recovery failed -> unhandled
  std::atomic<uint64_t> unprotect_vetoes{0};       // TriggerCallbacks left page protected
  std::atomic<uint64_t> any_watched_false{0};      // TriggerCallbacks found nothing watched
  std::atomic<uint64_t> rearm_races{0};            // re-arm of last-fault page within 5ms
  std::atomic<uint64_t> protect_ro_watched{0};     // guest made watched pages non-writable
  std::atomic<uint64_t> shadow_disagreements{0};   // shadow != kernel truth at fault
  std::atomic<uint64_t> failsafe_fires{0};         // consecutive-fault failsafe triggered
  std::atomic<uint64_t> consecutive_max{0};        // worst same-page fault streak seen

  // --- last-fault snapshot (for the arm-side race check) ---
  std::atomic<uint64_t> last_fault_host_page{0};
  std::atomic<uint64_t> last_fault_ns{0};

  // --- consecutive same-page tracking (updated only in the fault path) ---
  std::atomic<uint64_t> consec_page{0};
  std::atomic<uint64_t> consec_count{0};

  // --- event ring ---
  std::atomic<uint32_t> ring_next{0};
  FaultDiagRecord ring[kRingSize];

  // Claim a slot and fill it. Safe from any context including the SIGSEGV
  // handler. Readers may observe torn records; that is acceptable.
  FaultDiagRecord& Claim(FaultDiagPath path) {
    uint32_t i = ring_next.fetch_add(1, std::memory_order_relaxed) & (kRingSize - 1);
    FaultDiagRecord& r = ring[i];
    r = FaultDiagRecord{};
    r.path = static_cast<uint8_t>(path);
    r.fault_seq = ww_faults_total.load(std::memory_order_relaxed);
    return r;
  }
};

// Process-wide instance. Trivially destructible layout on purpose: plain
// atomics and PODs, no static-destruction hazards.
FaultDiag& fault_diag();

// CLOCK_MONOTONIC in nanoseconds; async-signal-safe on POSIX.
uint64_t fault_diag_now_ns();

}  // namespace rex::system
