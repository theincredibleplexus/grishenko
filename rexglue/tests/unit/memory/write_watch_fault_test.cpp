/**
 * @file        write_watch_fault_test.cpp
 * @brief       Regression tests for write-watch fault resolution
 *
 * These tests drive the full arm -> guest write -> SIGSEGV -> resolve cycle
 * of the physical-memory write-watch machinery (EnableAccessCallbacks /
 * MMIOHandler::ExceptionCallback / PhysicalHeap::TriggerCallbacks) without a
 * GPU. They exist because of a live bug on Android: a guest write to a
 * watched page was reported "handled" but the page was never made writable
 * again, so the faulting instruction retried forever and wedged the game
 * (docs/HANDOFF-thor-gameplay-lockup.md in the GoldenEye-Recomp repo).
 *
 * Every scenario asserts the invariant the runtime must provide:
 * a guest write to committed, allocation-writable physical memory ALWAYS
 * completes in bounded time, no matter what the watch state is.
 *
 * IMPORTANT: this is a separate executable with a single TEST_CASE on
 * purpose. rex::arch::ExceptionHandler installs its SIGSEGV sigaction once
 * per process (guarded by a global flag), while Catch2's fatal-condition
 * handler saves/restores the signal disposition around every test case.
 * If a previous test case installed the rex handler, Catch2's restore
 * removes it and the global guard prevents re-installation - so any later
 * test case that faults would die. Keeping everything in one TEST_CASE in
 * a dedicated binary makes the handler chain valid both under ctest (one
 * process per test) and when running the binary directly.
 */

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#if defined(__linux__)
#include <sys/mman.h>
#endif

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/fault_diag.h>
#include <rex/system/xmemory.h>

namespace {

using namespace std::chrono_literals;

rex::memory::Memory& GetTestMemory() {
  static rex::memory::Memory memory;
  static bool initialized = false;
  if (!initialized) {
    rex::InitLogging();
    bool result = memory.Initialize();
    REQUIRE(result);
    initialized = true;
  }
  return memory;
}

rex::memory::BaseHeap* MutableHeap(const rex::memory::BaseHeap* heap) {
  return const_cast<rex::memory::BaseHeap*>(heap);
}

struct InvalidationCounter {
  std::atomic<uint64_t> count{0};

  static std::pair<uint32_t, uint32_t> Callback(void* context, uint32_t /*physical_start*/,
                                                uint32_t /*length*/, bool /*exact_range*/) {
    reinterpret_cast<InvalidationCounter*>(context)->count.fetch_add(1, std::memory_order_relaxed);
    // "Don't care" range per the PhysicalMemoryInvalidationCallback contract.
    return {0, UINT32_MAX};
  }
};

// Runs fn on a worker thread and waits up to `timeout` for completion.
// Returns false (leaving the thread detached and spinning) if fn wedged -
// which is exactly the infinite write-watch fault loop this file guards
// against. The spinning thread dies with the test process.
template <typename Fn>
bool CompletesWithin(std::chrono::milliseconds timeout, Fn&& fn) {
  std::atomic<bool> done{false};
  std::thread worker([&done, fn = std::forward<Fn>(fn)]() mutable {
    fn();
    done.store(true, std::memory_order_release);
  });
  auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(1ms);
  }
  if (!done.load(std::memory_order_acquire)) {
    worker.detach();
    return false;
  }
  worker.join();
  return true;
}

constexpr uint32_t kRWProtect = rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite;
constexpr uint32_t kAllocFlags =
    rex::memory::kMemoryAllocationReserve | rex::memory::kMemoryAllocationCommit;

}  // namespace

TEST_CASE("write-watched physical memory writes always complete", "[memory][write-watch]") {
  auto& memory = GetTestMemory();
  auto* heap = MutableHeap(memory.LookupHeap(0xA0000000));
  REQUIRE(heap != nullptr);
  auto* physical_heap = static_cast<rex::memory::PhysicalHeap*>(heap);

  InvalidationCounter counter;
  void* cb_handle =
      memory.RegisterPhysicalMemoryInvalidationCallback(InvalidationCounter::Callback, &counter);
  REQUIRE(cb_handle != nullptr);

  uint32_t addr = 0;
  REQUIRE(heap->Alloc(4096, 4096, kAllocFlags, kRWProtect, false, &addr));
  const uint32_t phys = physical_heap->GetPhysicalAddress(addr);
  volatile uint8_t* host = memory.TranslateVirtual<volatile uint8_t*>(addr);
  REQUIRE(host != nullptr);

  // --- Scenario 0: sanity - arm, write, callback fires, write completes. ---
  {
    INFO("scenario 0: plain watched write");
    memory.EnablePhysicalMemoryAccessCallbacks(phys, 4096, true, false);
    uint64_t before = counter.count.load();
    REQUIRE(CompletesWithin(2000ms, [&] { host[0] = 0x11; }));
    CHECK(host[0] == 0x11);
    CHECK(counter.count.load() > before);
    // Watch was consumed - a second write must not invalidate again.
    before = counter.count.load();
    REQUIRE(CompletesWithin(2000ms, [&] { host[1] = 0x22; }));
    CHECK(counter.count.load() == before);
  }

  // --- Scenario 1: the guest protect cycle (RO then RW) with a watch armed.
  // PhysicalHeap::Protect only fires TriggerCallbacks when making pages
  // writable again, so the RO step leaves the notify bit armed. ---
  {
    INFO("scenario 1: watch armed, Protect(RO), Protect(RW), write");
    memory.EnablePhysicalMemoryAccessCallbacks(phys, 4096, true, false);
    REQUIRE(heap->Protect(addr, 4096, rex::memory::kMemoryProtectRead, nullptr));
    REQUIRE(heap->Protect(addr, 4096, kRWProtect, nullptr));
    REQUIRE(CompletesWithin(2000ms, [&] { host[2] = 0x33; }));
    CHECK(host[2] == 0x33);
  }

  // --- Scenario 2: THE VETO. Watch armed while page RW, then guest makes the
  // page read-only (notify bit stays armed, page_table_ current_protect goes
  // non-RW), then a write faults. TriggerCallbacks sees the armed bit
  // (any_watched -> "handled") but vetoes the unprotect because
  // current_protect != kReadWrite. The write must still complete in bounded
  // time via the recovery path - allocation_protect is writable. A wedge here
  // is the Thor gameplay lockup. ---
  {
    INFO("scenario 2: watch armed, Protect(RO), write - unprotect veto");
    REQUIRE(heap->Protect(addr, 4096, kRWProtect, nullptr));
    memory.EnablePhysicalMemoryAccessCallbacks(phys, 4096, true, false);
    REQUIRE(heap->Protect(addr, 4096, rex::memory::kMemoryProtectRead, nullptr));
    REQUIRE(CompletesWithin(2000ms, [&] { host[3] = 0x44; }));
    CHECK(host[3] == 0x44);
    REQUIRE(heap->Protect(addr, 4096, kRWProtect, nullptr));
  }

  // --- Scenario 3: cross-alias - arm through the vA0 view, write through the
  // vE0 view of the same physical page (vE0 has a nonzero host_address_offset,
  // exercising the guest-page-number translation in the fault path). ---
  {
    INFO("scenario 3: arm via vA0, write via vE0 alias");
    memory.EnablePhysicalMemoryAccessCallbacks(phys, 4096, true, false);
    // The vE0 view is shifted: physical address P aliases guest
    // 0xE0000000 + P - 0x1000 (PhysicalHeap::GetPhysicalAddress adds 0x1000
    // for the vE0 heap).
    REQUIRE(phys >= 0x1000);
    volatile uint8_t* host_e0 =
        memory.TranslateVirtual<volatile uint8_t*>(0xE0000000 + phys - 0x1000);
    REQUIRE(host_e0 != nullptr);
    REQUIRE(CompletesWithin(2000ms, [&] { host_e0[4] = 0x55; }));
    CHECK(host[4] == 0x55);
  }

  // --- Scenario 4: re-arm race - a writer thread hammers the page while
  // another thread keeps re-arming the watch (the GPU worker's
  // SharedMemory::MakeRangeValid pattern). The writer must make continuous
  // forward progress; a wedge means a fault iteration was reported handled
  // without the page ever becoming writable. ---
  {
    INFO("scenario 4: writer vs re-arm race");
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> writes{0};
    std::atomic<bool> writer_exited{false};

    std::thread writer([&] {
      while (!stop.load(std::memory_order_relaxed)) {
        host[5] = static_cast<uint8_t>(writes.load(std::memory_order_relaxed));
        writes.fetch_add(1, std::memory_order_relaxed);
      }
      writer_exited.store(true, std::memory_order_release);
    });
    std::thread rearmer([&] {
      while (!stop.load(std::memory_order_relaxed)) {
        memory.EnablePhysicalMemoryAccessCallbacks(phys, 4096, true, false);
        std::this_thread::yield();
      }
    });

    std::this_thread::sleep_for(2s);
    uint64_t mid = writes.load();
    std::this_thread::sleep_for(1s);
    uint64_t end = writes.load();
    stop.store(true);
    rearmer.join();

    // The writer must have progressed during the final second AND be able to
    // exit (i.e. it is not stuck inside a single faulting instruction).
    CHECK(end > mid);
    auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!writer_exited.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(1ms);
    }
    if (writer_exited.load(std::memory_order_acquire)) {
      writer.join();
    } else {
      writer.detach();
    }
    REQUIRE(writer_exited.load());
  }

  // --- Scenario 5 (Linux only): stale protection shadow. Make the kernel
  // protection diverge from rex's shadow by calling mprotect() directly,
  // the way any code path that bypasses rex::memory::Protect would. The
  // shadow then claims the page is writable while the kernel faults the
  // write - without the kernel-truth cross-check in the fault handler this
  // loops forever (hypothesis S2 for the Thor gameplay lockup). ---
#if defined(__linux__)
  {
    INFO("scenario 5: shadow says RW, kernel says RO - stale-shadow loop");
    auto& diag = rex::system::fault_diag();
    uint64_t disagreements_before = diag.shadow_disagreements.load();
    // Shadow records RW...
    REQUIRE(heap->Protect(addr, 4096, kRWProtect, nullptr));
    // ...kernel says RO, behind rex's back.
    REQUIRE(mprotect(const_cast<uint8_t*>(host), 4096, PROT_READ) == 0);
    REQUIRE(CompletesWithin(2000ms, [&] { host[6] = 0x66; }));
    CHECK(host[6] == 0x66);
    CHECK(diag.shadow_disagreements.load() > disagreements_before);
  }
#endif

  heap->Release(addr, nullptr);
  memory.UnregisterPhysicalMemoryInvalidationCallback(cb_handle);
}
