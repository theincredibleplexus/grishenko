/**
 * @file        tests/unit/graphics/register_restore_test.cpp
 * @brief       Unit tests for putting GPU register values back as they were
 *              at an earlier moment (the drawing side of a checkpoint).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <cstdint>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <rex/graphics/register_restore.h>
#include <rex/graphics/registers.h>

namespace {

using rex::graphics::PutBackRegisters;
using Written = std::vector<std::pair<uint32_t, uint32_t>>;

constexpr uint32_t kCount = 0x5003;
constexpr uint32_t kFloat = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_000_X + 20;
constexpr uint32_t kFetch = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + 7;
constexpr uint32_t kBool = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031;
constexpr uint32_t kLoop = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_LOOP_31;

struct Registers {
  std::vector<uint32_t> now = std::vector<uint32_t>(kCount, 0);
  std::vector<uint32_t> kept = std::vector<uint32_t>(kCount, 0);
  Written written;

  void PutBack() {
    PutBackRegisters(now.data(), kept.data(), kCount, [this](uint32_t index, uint32_t value) {
      written.emplace_back(index, value);
      now[index] = value;
    });
  }
};

}  // namespace

// A backend keeps its own copies of the shader constants and of what is bound
// to each texture slot, and only looks at them again when the game writes one.
// Putting a value back behind its back leaves it drawing with the old one.
TEST_CASE("register restore: a changed shader constant is written the way the game writes it",
          "[register_restore][checkpoint]") {
  Registers r;
  r.now[kFloat] = 1;
  r.kept[kFloat] = 2;
  r.now[kFetch] = 3;
  r.kept[kFetch] = 4;
  r.now[kBool] = 5;
  r.kept[kBool] = 6;
  r.now[kLoop] = 7;
  r.kept[kLoop] = 8;
  r.PutBack();

  CHECK(r.written == Written{{kFloat, 2}, {kFetch, 4}, {kBool, 6}, {kLoop, 8}});
  CHECK(r.now == r.kept);
}

TEST_CASE("register restore: a shader constant that is the same is left alone",
          "[register_restore][checkpoint]") {
  Registers r;
  r.now[kFloat] = 9;
  r.kept[kFloat] = 9;
  r.PutBack();

  CHECK(r.written.empty());
}

// Writes to some other registers do things: a scratch register writes to
// memory, the gamma ramp ones step through a table. Those values go back
// without the write.
TEST_CASE("register restore: every other register is set without a write",
          "[register_restore][checkpoint]") {
  Registers r;
  const uint32_t others[] = {0,
                             rex::graphics::XE_GPU_REG_SCRATCH_REG0,
                             rex::graphics::XE_GPU_REG_COHER_STATUS_HOST,
                             rex::graphics::XE_GPU_REG_DC_LUT_RW_INDEX,
                             rex::graphics::XE_GPU_REG_SHADER_CONSTANT_000_X - 1,
                             rex::graphics::XE_GPU_REG_SHADER_CONSTANT_LOOP_31 + 1,
                             kCount - 1};
  uint32_t value = 100;
  for (uint32_t index : others) {
    r.now[index] = value++;
    r.kept[index] = value++;
  }
  r.PutBack();

  CHECK(r.written.empty());
  CHECK(r.now == r.kept);
}
