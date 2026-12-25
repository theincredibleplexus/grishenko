/**
 * @file        rex/graphics/register_restore.h
 * @brief       Putting GPU register values back as they were at an earlier
 *              moment, in a way the drawing backend gets to hear about.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <cstdint>

#include <rex/graphics/registers.h>

namespace rex::graphics {

// The registers a backend keeps its own copy of: the shader constants (floats,
// fetch, bools, loops). It looks at them again only when one is written.
constexpr bool IsShaderConstantRegister(uint32_t index) {
  return index >= XE_GPU_REG_SHADER_CONSTANT_000_X && index <= XE_GPU_REG_SHADER_CONSTANT_LOOP_31;
}

// Makes `now` hold what `kept` holds. A shader constant that differs goes
// through write(index, value), the way a write by the game does, so the
// backend drops its copy; write must store the value. Every other register is
// set directly: a write to some of them does more than store (a scratch
// register writes to memory, the gamma ramp ones step through a table), and
// the backends read the rest fresh for each draw.
template <typename Write>
void PutBackRegisters(uint32_t* now, const uint32_t* kept, uint32_t count, Write&& write) {
  for (uint32_t index = 0; index < count; ++index) {
    if (now[index] == kept[index]) {
      continue;
    }
    if (IsShaderConstantRegister(index)) {
      write(index, kept[index]);
    } else {
      now[index] = kept[index];
    }
  }
}

}  // namespace rex::graphics
