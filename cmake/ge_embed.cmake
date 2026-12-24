# Turns a file into a C++ header holding its bytes, so fonts and artwork are
# compiled into the game and need no files beside it at run time.
#
#   cmake -DINPUT=<file> -DOUTPUT=<header> -DSYMBOL=<name> -P ge_embed.cmake
#
# The header defines
#   inline constexpr unsigned char kGeEmbed_<name>[]
#   inline constexpr std::size_t   kGeEmbed_<name>_size

if(NOT INPUT OR NOT OUTPUT OR NOT SYMBOL)
  message(FATAL_ERROR "ge_embed.cmake needs -DINPUT=, -DOUTPUT= and -DSYMBOL=")
endif()
if(NOT EXISTS "${INPUT}")
  message(FATAL_ERROR "ge_embed.cmake: no such file: ${INPUT}")
endif()

file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" hex_length)
if(hex_length EQUAL 0)
  message(FATAL_ERROR "ge_embed.cmake: ${INPUT} is empty")
endif()
# 24 bytes to a line.
string(REGEX REPLACE "([0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f])"
       "\\1\n" hex "${hex}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")

get_filename_component(input_name "${INPUT}" NAME)
set(content "// Generated at build time by cmake/ge_embed.cmake from \"${input_name}\". Do not edit.
#pragma once
#include <cstddef>
inline constexpr unsigned char kGeEmbed_${SYMBOL}[] = {
${bytes}
};
inline constexpr std::size_t kGeEmbed_${SYMBOL}_size = sizeof(kGeEmbed_${SYMBOL});
")

set(existing "")
if(EXISTS "${OUTPUT}")
  file(READ "${OUTPUT}" existing)
endif()
if(NOT existing STREQUAL content)
  file(WRITE "${OUTPUT}" "${content}")
endif()
