# Checks cmake/ge_embed.cmake, the build step that compiles a file's bytes into
# the game. Run it by itself:
#
#   cmake -P tests/embed_script_test.cmake
#
# It works in a folder of its own under the system's temporary folder and
# prints "embed script: all checks passed" when everything holds.

get_filename_component(here "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
set(script "${here}/../cmake/ge_embed.cmake")
string(RANDOM LENGTH 8 tag)
if(DEFINED ENV{TEMP})
  file(TO_CMAKE_PATH "$ENV{TEMP}" temp)
else()
  set(temp "/tmp")
endif()
set(work "${temp}/ge_embed_test_${tag}")
file(MAKE_DIRECTORY "${work}")
set(failures 0)

function(run_embed out_rc input output)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}" -DSYMBOL=piece ${ARGN}
            -P "${script}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE ignored_out ERROR_VARIABLE ignored_err)
  set(${out_rc} "${rc}" PARENT_SCOPE)
endfunction()

function(check what condition)
  if(${condition})
    message(STATUS "ok: ${what}")
  else()
    message(STATUS "FAILED: ${what}")
    math(EXPR n "${failures} + 1")
    set(failures "${n}" PARENT_SCOPE)
  endif()
endfunction()

function(read_header out_var path)
  set(text "")
  if(EXISTS "${path}")
    file(READ "${path}" text)
  endif()
  set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

set(piece "${work}/piece.bin")
set(header "${work}/ge_embed_piece.h")

# 1. A piece that is there is compiled in, byte for byte.
file(WRITE "${piece}" "abc")
run_embed(rc "${piece}" "${header}" -DOPTIONAL=1)
read_header(text "${header}")
set(ok FALSE)
if(rc EQUAL 0 AND text MATCHES "0x61,0x62,0x63," AND text MATCHES "kGeEmbed_piece_size = sizeof\\(kGeEmbed_piece\\)")
  set(ok TRUE)
endif()
check("a piece that is there is embedded" ok)

# 2. Run again with nothing changed: the header is left alone, so nothing that
#    includes it is compiled again.
file(APPEND "${header}" "// mark left by the test\n")
run_embed(rc "${piece}" "${header}" -DOPTIONAL=1)
read_header(text "${header}")
set(ok FALSE)
if(rc EQUAL 0 AND text MATCHES "mark left by the test")
  set(ok TRUE)
endif()
check("an unchanged piece does not rewrite its header" ok)

# 3. The piece is taken away after a build that had it: the build goes on and
#    the game is given an empty stand-in.
file(REMOVE "${piece}")
run_embed(rc "${piece}" "${header}" -DOPTIONAL=1)
read_header(text "${header}")
set(ok FALSE)
if(rc EQUAL 0 AND text MATCHES "kGeEmbed_piece_size = 0;" AND NOT text MATCHES "0x61")
  set(ok TRUE)
endif()
check("an optional piece that has gone missing becomes an empty stand-in" ok)

# 4. An empty file is treated the same way.
file(WRITE "${piece}" "")
run_embed(rc "${piece}" "${header}" -DOPTIONAL=1)
read_header(text "${header}")
set(ok FALSE)
if(rc EQUAL 0 AND text MATCHES "kGeEmbed_piece_size = 0;")
  set(ok TRUE)
endif()
check("an optional piece that is an empty file becomes an empty stand-in" ok)

# 5. The piece is put (back) after a build without it: it is picked up.
file(WRITE "${piece}" "xyz")
run_embed(rc "${piece}" "${header}" -DOPTIONAL=1)
read_header(text "${header}")
set(ok FALSE)
if(rc EQUAL 0 AND text MATCHES "0x78,0x79,0x7a," AND NOT text MATCHES "kGeEmbed_piece_size = 0;")
  set(ok TRUE)
endif()
check("an optional piece that appears is embedded on the next build" ok)

# 6. A piece the game cannot do without (the fonts kept in the repository)
#    still stops the build when it is missing.
set(required_header "${work}/ge_embed_required.h")
run_embed(rc "${work}/not-there.bin" "${required_header}")
set(ok FALSE)
if(NOT rc EQUAL 0 AND NOT EXISTS "${required_header}")
  set(ok TRUE)
endif()
check("a required piece that is missing stops the build" ok)

file(REMOVE_RECURSE "${work}")
if(failures GREATER 0)
  message(FATAL_ERROR "embed script: ${failures} check(s) failed")
endif()
message(STATUS "embed script: all checks passed")
