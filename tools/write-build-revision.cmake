# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# The Classic container wrapper can supply the host commit when Git is outside the mount.
set(commit "$ENV{GLOBE_BUILD_COMMIT}")
if(commit STREQUAL "" AND EXISTS "${SOURCE_ROOT}/.git")
  execute_process(COMMAND git -C "${SOURCE_ROOT}" show -s --format=%H%x20%ct HEAD
    OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
    RESULT_VARIABLE git_result)
  if(NOT git_result STREQUAL "0")
    set(commit "")
  endif()
endif()
if(commit STREQUAL "")
  file(STRINGS "${SOURCE_ROOT}/tools/build-commit.txt" commit)
  if(commit STREQUAL "$Format:%H %ct$")
    set(commit "")
  endif()
endif()

set(revision "")
set(commit_date "")
if(NOT commit STREQUAL "")
  if(NOT commit MATCHES "^([0-9a-f]+) ([0-9]+)$")
    message(FATAL_ERROR "Expected a Git commit hash and epoch in the build metadata")
  endif()
  set(revision "${CMAKE_MATCH_1}")
  set(epoch "${CMAKE_MATCH_2}")
  string(LENGTH "${revision}" revision_length)
  if(NOT revision_length EQUAL 40 AND NOT revision_length EQUAL 64)
    message(FATAL_ERROR "Expected a full Git commit hash in the build metadata")
  endif()
  # Use the actual commit epoch, independent of the packaging SOURCE_DATE_EPOCH.
  set(ENV{SOURCE_DATE_EPOCH} "${epoch}")
  string(TIMESTAMP commit_date "%Y-%m-%d" UTC)
endif()

# file(CONFIGURE) preserves the timestamp when the contents are unchanged.
file(CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include <string_view>
namespace globe {
inline constexpr std::string_view kBuildRevision = "@revision@";
inline constexpr std::string_view kBuildCommitDate = "@commit_date@";
}
]=] @ONLY)
