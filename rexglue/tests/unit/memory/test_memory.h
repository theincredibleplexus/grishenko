/**
 * @file        tests/unit/memory/test_memory.h
 * @brief       The one guest memory the memory tests share. It maps the whole
 *              guest address space, so a test run makes it once.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <rex/logging.h>
#include <rex/system/xmemory.h>

inline rex::memory::Memory& TestMemory() {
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
