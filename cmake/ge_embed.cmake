# Turns a file into a C++ header holding its bytes, so fonts and artwork are
# compiled into the game and need no files beside it at run time.
#
#   cmake -DINPUT=<file> -DOUTPUT=<header> -DSYMBOL=<name> [-DOPTIONAL=1] -P ge_embed.cmake
#
# The header defines
#   inline constexpr unsigned char kGeEmbed_<name>[]
#   inline constexpr std::size_t   kGeEmbed_<name>_size
#
# With -DOPTIONAL=1 a file that is missing or empty is not an error: the header
# then holds a one-byte stand-in and a size of 0, which the game reads as "not
# there". That is decided here, when the game is built, and not when the build
# folder is set up, so a piece can be added or taken away between builds.
#
# The header's first line says what it was made from. A header that already
# says the same is left alone, so running this on every build costs one read
# of the file and compiles nothing again.
#
# Checked by tests/embed_script_test.cmake.

if(NOT INPUT OR NOT OUTPUT OR NOT SYMBOL)
  message(FATAL_ERROR "ge_embed.cmake needs -DINPUT=, -DOUTPUT= and -DSYMBOL=")
endif()

set(have FALSE)
if(EXISTS "${INPUT}" AND NOT IS_DIRECTORY "${INPUT}")
  file(SIZE "${INPUT}" input_size)
  if(input_size GREATER 0)
    set(have TRUE)
  endif()
endif()
get_filename_component(input_name "${INPUT}" NAME)
if(have)
  file(SHA256 "${INPUT}" input_hash)
  set(made_from "sha256 ${input_hash}")
elseif(OPTIONAL)
  set(made_from "nothing: the file is missing or empty")
else()
  message(FATAL_ERROR "ge_embed.cmake: ${INPUT} is missing or empty")
endif()
set(first_line "// Generated at build time by cmake/ge_embed.cmake from \"${input_name}\" (${made_from}). Do not edit.")

if(EXISTS "${OUTPUT}")
  file(STRINGS "${OUTPUT}" existing_first_line LIMIT_COUNT 1)
  if(existing_first_line STREQUAL first_line)
    return()
  endif()
endif()

if(have)
  file(READ "${INPUT}" hex HEX)
  # 24 bytes to a line.
  string(REGEX REPLACE "([0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f])"
         "\\1\n" hex "${hex}")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  set(body "inline constexpr unsigned char kGeEmbed_${SYMBOL}[] = {
${bytes}
};
inline constexpr std::size_t kGeEmbed_${SYMBOL}_size = sizeof(kGeEmbed_${SYMBOL});
")
else()
  message(STATUS "Artwork: no \"${input_name}\" to build in; the game does without it")
  set(body "inline constexpr unsigned char kGeEmbed_${SYMBOL}[] = {0};  // a stand-in: the piece is not there
inline constexpr std::size_t kGeEmbed_${SYMBOL}_size = 0;
")
endif()

file(WRITE "${OUTPUT}" "${first_line}
#pragma once
#include <cstddef>
${body}")
