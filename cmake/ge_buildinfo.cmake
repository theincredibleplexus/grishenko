# Writes ge_build_info.h: app name, version and a build id for the log header.
#
# Run at build time (so the id is never stale):
#   cmake -DGAME_DIR=<repo> -DSDK_DIR=<sdk repo> -DOUT=<header path> -P ge_buildinfo.cmake
#
# The version is read from android/app/build.gradle so there is one place to
# change it. The build id is "<game commit>[+]/<sdk commit>[+] <UTC time>", where
# "+" means that repo had uncommitted changes to tracked files.

function(ge_git_id dir out_var)
  set(id "unknown")
  find_program(GE_GIT_EXECUTABLE git)
  if(GE_GIT_EXECUTABLE AND IS_DIRECTORY "${dir}")
    execute_process(
      COMMAND "${GE_GIT_EXECUTABLE}" -C "${dir}" rev-parse --short HEAD
      OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET RESULT_VARIABLE rc)
    if(rc EQUAL 0 AND NOT head STREQUAL "")
      set(id "${head}")
      execute_process(
        COMMAND "${GE_GIT_EXECUTABLE}" -C "${dir}" status --porcelain --untracked-files=no
        OUTPUT_VARIABLE dirty OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET RESULT_VARIABLE rc)
      if(rc EQUAL 0 AND NOT dirty STREQUAL "")
        string(APPEND id "+")
      endif()
    endif()
  endif()
  set(${out_var} "${id}" PARENT_SCOPE)
endfunction()

set(version_name "dev")
set(version_code "0")
set(gradle_file "${GAME_DIR}/android/app/build.gradle")
if(EXISTS "${gradle_file}")
  file(READ "${gradle_file}" gradle_text)
  if(gradle_text MATCHES "versionName[ \t]+'([^'\n]+)'")
    set(version_name "${CMAKE_MATCH_1}")
  endif()
  if(gradle_text MATCHES "versionCode[ \t]+([0-9]+)")
    set(version_code "${CMAKE_MATCH_1}")
  endif()
endif()

ge_git_id("${GAME_DIR}" game_id)
ge_git_id("${SDK_DIR}" sdk_id)
string(TIMESTAMP built_at "%Y-%m-%d %H:%M UTC" UTC)

set(content "// Generated at build time by cmake/ge_buildinfo.cmake. Do not edit.
#pragma once
#define GE_APP_NAME \"Goldeneyes\"
#define GE_APP_VERSION \"${version_name} (${version_code})\"
#define GE_BUILD_ID \"${game_id}/${sdk_id} ${built_at}\"
")

set(existing "")
if(EXISTS "${OUT}")
  file(READ "${OUT}" existing)
endif()
if(NOT existing STREQUAL content)
  file(WRITE "${OUT}" "${content}")
endif()
