/**
 * @file        tests/unit/memory/checkpoint_test.cpp
 * @brief       Unit tests for Memory::SaveCheckpoint / RestoreCheckpoint: the
 *              guest's memory put back as it was at an earlier moment of the
 *              same run.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <rex/memory/utils.h>
#include <rex/stream.h>
#include <rex/system/xmemory.h>

#include "test_memory.h"

namespace {

using rex::memory::BaseHeap;
using rex::memory::HeapAllocationInfo;
using rex::memory::Memory;

constexpr uint32_t kCommit =
    rex::memory::kMemoryAllocationReserve | rex::memory::kMemoryAllocationCommit;
constexpr uint32_t kReadWrite = rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite;
constexpr uint32_t kBlock = 0x20000;  // two pages of the 64 KB heap used below

std::vector<uint8_t> Take(Memory& memory) {
  std::vector<uint8_t> kept(memory.CheckpointBytes());
  rex::stream::ByteStream stream(kept.data(), kept.size());
  REQUIRE(memory.SaveCheckpoint(&stream));
  // What it says it needs is what it writes.
  REQUIRE(stream.offset() == kept.size());
  return kept;
}

bool Load(Memory& memory, std::vector<uint8_t>& kept) {
  rex::stream::ByteStream stream(kept.data(), kept.size());
  return memory.RestoreCheckpoint(&stream);
}

uint32_t StateAt(BaseHeap* heap, uint32_t address) {
  HeapAllocationInfo info{};
  REQUIRE(heap->QueryRegionInfo(address, &info));
  return info.state;
}

// A committed block in the 0x40000000 heap, filled with one value.
uint32_t Block(Memory& memory, uint8_t fill) {
  uint32_t address = 0;
  REQUIRE(memory.LookupHeap(0x40000000)
              ->Alloc(kBlock, 0x10000, kCommit, kReadWrite, false, &address));
  std::memset(memory.TranslateVirtual<uint8_t*>(address), fill, kBlock);
  return address;
}

bool AllAre(const uint8_t* bytes, size_t count, uint8_t value) {
  for (size_t i = 0; i < count; ++i) {
    if (bytes[i] != value) {
      return false;
    }
  }
  return true;
}

}  // namespace

TEST_CASE("checkpoint: memory holds again what it held when the checkpoint was taken",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t address = Block(memory, 0xA5);
  auto* bytes = memory.TranslateVirtual<uint8_t*>(address);

  auto kept = Take(memory);
  std::memset(bytes, 0x5A, kBlock);
  REQUIRE(Load(memory, kept));

  CHECK(AllAre(bytes, kBlock, 0xA5));
  memory.LookupHeap(address)->Release(address);
}

TEST_CASE("checkpoint: memory allocated since is free again", "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0x40000000);
  auto kept = Take(memory);
  const uint32_t free_before = heap->unreserved_page_count();

  const uint32_t later = Block(memory, 0x11);
  REQUIRE(heap->unreserved_page_count() < free_before);
  REQUIRE(Load(memory, kept));

  CHECK(StateAt(heap, later) == 0);
  CHECK(heap->unreserved_page_count() == free_before);
}

TEST_CASE("checkpoint: memory let go since is back, with what it held", "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0x40000000);
  const uint32_t address = Block(memory, 0xC3);
  auto* bytes = memory.TranslateVirtual<uint8_t*>(address);

  auto kept = Take(memory);
  REQUIRE(heap->Release(address));
  REQUIRE(StateAt(heap, address) == 0);
  REQUIRE(Load(memory, kept));

  CHECK((StateAt(heap, address) & rex::memory::kMemoryAllocationCommit) != 0);
  CHECK(AllAre(bytes, kBlock, 0xC3));
  heap->Release(address);
}

TEST_CASE("checkpoint: a read-only page comes back read-only, with what it held",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0x40000000);
  const uint32_t address = Block(memory, 0xA5);
  auto* bytes = memory.TranslateVirtual<uint8_t*>(address);
  REQUIRE(heap->Protect(address, kBlock, rex::memory::kMemoryProtectRead));

  auto kept = Take(memory);
  REQUIRE(heap->Protect(address, kBlock, kReadWrite));
  std::memset(bytes, 0x5A, kBlock);
  REQUIRE(Load(memory, kept));

  CHECK(AllAre(bytes, kBlock, 0xA5));
  uint32_t protect = 0;
  REQUIRE(heap->QueryProtect(address, &protect));
  CHECK(protect == rex::memory::kMemoryProtectRead);
  // And the host agrees, where it can be asked.
  size_t length = kBlock;
  rex::memory::PageAccess access = rex::memory::PageAccess::kNoAccess;
  if (rex::memory::QueryProtect(bytes, length, access)) {
    CHECK(access == rex::memory::PageAccess::kReadOnly);
  }

  heap->Protect(address, kBlock, kReadWrite);
  heap->Release(address);
}

TEST_CASE("checkpoint: a page made read-only since can be written again", "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0x40000000);
  const uint32_t address = Block(memory, 0xA5);
  auto* bytes = memory.TranslateVirtual<uint8_t*>(address);

  auto kept = Take(memory);
  std::memset(bytes, 0x5A, kBlock);
  REQUIRE(heap->Protect(address, kBlock, rex::memory::kMemoryProtectRead));
  REQUIRE(Load(memory, kept));

  CHECK(AllAre(bytes, kBlock, 0xA5));
  uint32_t protect = 0;
  REQUIRE(heap->QueryProtect(address, &protect));
  CHECK(protect == kReadWrite);
  bytes[0] = 0x77;  // faults if the host still has it read-only
  CHECK(bytes[0] == 0x77);
  heap->Release(address);
}

TEST_CASE("checkpoint: physical memory comes back, whichever way it is looked at",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0xA0000000);
  uint32_t address = 0;
  REQUIRE(heap->Alloc(kBlock, 0x10000, kCommit, kReadWrite, false, &address));
  auto* through_view = memory.TranslateVirtual<uint8_t*>(address);
  auto* direct = memory.TranslatePhysical<uint8_t*>(address & 0x1FFFFFFF);
  std::memset(through_view, 0xA5, kBlock);
  REQUIRE(AllAre(direct, kBlock, 0xA5));

  auto kept = Take(memory);
  std::memset(through_view, 0x5A, kBlock);
  REQUIRE(Load(memory, kept));

  CHECK(AllAre(through_view, kBlock, 0xA5));
  CHECK(AllAre(direct, kBlock, 0xA5));
  heap->Release(address);
}

TEST_CASE("checkpoint: physical memory allocated since is free again in its view",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  auto* heap = memory.LookupHeap(0xA0000000);
  auto kept = Take(memory);

  uint32_t later = 0;
  REQUIRE(heap->Alloc(kBlock, 0x10000, kCommit, kReadWrite, false, &later));
  REQUIRE(Load(memory, kept));

  CHECK(StateAt(heap, later) == 0);
  // The same room can be handed out again.
  uint32_t again = 0;
  REQUIRE(heap->AllocFixed(later, kBlock, 0x10000, kCommit, kReadWrite));
  CHECK(StateAt(heap, later) != 0);
  (void)again;
  heap->Release(later);
}

TEST_CASE("checkpoint: something that is not this memory's checkpoint is refused",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t address = Block(memory, 0xA5);
  auto* bytes = memory.TranslateVirtual<uint8_t*>(address);

  std::vector<uint8_t> not_one(memory.CheckpointBytes(), 0);
  CHECK_FALSE(Load(memory, not_one));
  CHECK(AllAre(bytes, kBlock, 0xA5));
  memory.LookupHeap(address)->Release(address);
}

TEST_CASE("checkpoint: one that has outgrown its room is refused, and nothing is written past it",
          "[memory][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t address = Block(memory, 0xA5);

  // The room is measured, and then more memory is committed before the copy.
  const size_t room = memory.CheckpointBytes();
  const uint32_t later = Block(memory, 0x5A);
  REQUIRE(memory.CheckpointBytes() > room);

  // The stream is told of `room` bytes; what lies beyond is not its own.
  constexpr size_t kBeyond = 0x40000;
  std::vector<uint8_t> kept(room + kBeyond, 0xEE);
  rex::stream::ByteStream stream(kept.data(), room);
  CHECK_FALSE(memory.SaveCheckpoint(&stream));
  CHECK(stream.offset() <= room);
  CHECK(AllAre(kept.data() + room, kBeyond, 0xEE));

  // With the room it needs now, it is taken as before.
  auto whole = Take(memory);
  CHECK(whole.size() > room);

  memory.LookupHeap(later)->Release(later);
  memory.LookupHeap(address)->Release(address);
}
