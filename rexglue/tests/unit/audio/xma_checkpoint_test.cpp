/**
 * @file        tests/unit/audio/xma_checkpoint_test.cpp
 * @brief       Unit tests for what a checkpoint keeps of an XMA decoder
 *              context: the host's half of a sound the guest is playing.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <rex/audio/xma/context.h>
#include <rex/stream.h>
#include <rex/system/xmemory.h>

#include "../memory/test_memory.h"

namespace {

using rex::audio::XmaContext;

// Guest memory for one context's data, as the decoder gives each context.
uint32_t ContextData(rex::memory::Memory& memory) {
  uint32_t address = 0;
  REQUIRE(memory.LookupHeap(0x40000000)
              ->Alloc(0x10000, 0x10000,
                      rex::memory::kMemoryAllocationReserve | rex::memory::kMemoryAllocationCommit,
                      rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite, false,
                      &address));
  return address;
}

std::vector<uint8_t> Keep(XmaContext& context) {
  std::vector<uint8_t> kept(XmaContext::kCheckpointBytes);
  rex::stream::ByteStream stream(kept.data(), kept.size());
  context.SaveCheckpoint(&stream);
  REQUIRE(stream.offset() == kept.size());
  return kept;
}

void PutBack(XmaContext& context, std::vector<uint8_t>& kept) {
  rex::stream::ByteStream stream(kept.data(), kept.size());
  context.RestoreCheckpoint(&stream);
  REQUIRE(stream.offset() == kept.size());
}

}  // namespace

// The guest goes back to a moment when it was playing a sound. Without this
// the host has the context down as given back, never decodes for it again,
// and the guest waits out its time limit on every request.
TEST_CASE("xma checkpoint: a context given back since is in use again", "[xma][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t data = ContextData(memory);
  XmaContext context;
  REQUIRE(context.Setup(7, &memory, data) == 0);
  context.set_is_allocated(true);
  context.Enable();

  auto kept = Keep(context);
  context.Disable();
  context.Release();
  REQUIRE_FALSE(context.is_allocated());
  REQUIRE_FALSE(context.is_enabled());
  PutBack(context, kept);

  CHECK(context.is_allocated());
  CHECK(context.is_enabled());
  memory.LookupHeap(data)->Release(data);
}

// And the other way round: a context the guest took after that moment is one
// it knows nothing of any more.
TEST_CASE("xma checkpoint: a context taken since is free again", "[xma][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t data = ContextData(memory);
  XmaContext context;
  REQUIRE(context.Setup(8, &memory, data) == 0);

  auto kept = Keep(context);
  context.set_is_allocated(true);
  context.Enable();
  PutBack(context, kept);

  CHECK_FALSE(context.is_allocated());
  CHECK_FALSE(context.is_enabled());
  memory.LookupHeap(data)->Release(data);
}

TEST_CASE("xma checkpoint: a context that was allocated but not playing stays that way",
          "[xma][checkpoint]") {
  auto& memory = TestMemory();
  const uint32_t data = ContextData(memory);
  XmaContext context;
  REQUIRE(context.Setup(9, &memory, data) == 0);
  context.set_is_allocated(true);

  auto kept = Keep(context);
  context.Enable();
  PutBack(context, kept);

  CHECK(context.is_allocated());
  CHECK_FALSE(context.is_enabled());
  memory.LookupHeap(data)->Release(data);
}
