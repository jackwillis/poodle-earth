# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# The container wrapper supplies the host revision, including for linked Git worktrees.
set(revision "$ENV{GLOBE_BUILD_REVISION}")
if(revision STREQUAL "" AND EXISTS "${SOURCE_ROOT}/.git")
  execute_process(COMMAND git -C "${SOURCE_ROOT}" rev-parse --verify HEAD
    OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
    RESULT_VARIABLE git_result)
  if(NOT git_result STREQUAL "0")
    set(revision "")
  endif()
endif()
if(NOT revision STREQUAL "")
  string(LENGTH "${revision}" revision_length)
  if(NOT revision MATCHES "^[0-9a-f]+$" OR
     (NOT revision_length EQUAL 40 AND NOT revision_length EQUAL 64))
    message(FATAL_ERROR "Expected a full Git commit hash in GLOBE_BUILD_REVISION")
  endif()
endif()
# file(CONFIGURE) preserves the timestamp when the contents are unchanged.
file(CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
  // SPDX-License-Identifier: GPL-3.0-or-later
  // Copyright (c) 2026 Jack Willis
  #pragma once
  #include <string_view>
  namespace globe {
  inline constexpr std::string_view kBuildRevision = "@revision@";
  }
]=] @ONLY)
