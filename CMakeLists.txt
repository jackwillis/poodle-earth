# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
cmake_minimum_required(VERSION 3.20)
project(poodle-earth VERSION 0.1.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GLOBE_SANITIZE "Build with AddressSanitizer and UBSan (host only)" OFF)
option(GLOBE_COVERAGE "Instrument portable code for GCC host coverage" OFF)
option(GLOBE_BUILD_TESTS "Build the unit tests" ON)

if(GLOBE_COVERAGE)
  if(CMAKE_CROSSCOMPILING OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "GLOBE_COVERAGE requires a native GCC build")
  endif()
  if(GLOBE_SANITIZE)
    message(FATAL_ERROR "Use separate build directories for coverage and sanitizers")
  endif()
endif()

# The core targets old, small systems: no exceptions, no RTTI, anywhere.
add_library(globe_core
  src/core/geometry.cpp
  src/core/projection.cpp
  src/core/trackball.cpp
  src/core/app.cpp
  src/core/controls.cpp
  src/core/font_roles.cpp
  src/core/countries.cpp
  src/core/places.cpp
  src/core/strings.cpp
  src/core/trace.cpp
  src/core/find.cpp
  src/data/grid_codec.cpp
  src/data/landclasses.cpp
  src/data/elevation.cpp
  src/data/countries.cpp
  src/data/places.cpp
  src/data/atlas.cpp
  src/data/crc32.cpp
  src/render/framebuffer.cpp
  src/render/raster.cpp
  src/render/render.cpp
  src/render/terrain.cpp
  src/render/places.cpp
  src/render/map_names.cpp
  src/render/highlight.cpp
  src/render/daynight.cpp
  src/render/measure.cpp
  src/render/overlays.cpp
  src/render/label_layout.cpp
  src/render/hover_name.cpp
  src/render/zoom.cpp
  src/render/shown_frame.cpp
  src/render/scale_overlay.cpp
  src/render/compass_overlay.cpp
  src/render/refine_runner.cpp)
target_include_directories(globe_core PUBLIC include)
target_compile_options(globe_core PUBLIC -fno-exceptions -fno-rtti)
target_compile_options(globe_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

# Platform-neutral helpers shared by every front end (pixel layout conversion, timing summaries,
# command-line parsing). No OS headers, so they are tested anywhere and reusable for Mac OS 9.
add_library(globe_platform_common
  src/platform/common/elevation_packs.cpp
  src/platform/common/pixel_format.cpp
  src/platform/common/frame_stats.cpp
  src/platform/common/cli.cpp)
target_include_directories(globe_platform_common PUBLIC src/platform/common)
target_link_libraries(globe_platform_common PUBLIC globe_core)

# The one platform-specific piece of the common code: each platform supplies its own clock.
add_library(globe_clock_posix src/platform/common/clock_posix.cpp)
target_include_directories(globe_clock_posix PUBLIC src/platform/common)

# Explicit headless startup kernel: no data embedding, no timed output or runtime changes.
add_executable(globe-grid-vector-bench src/platform/bench/grid_vectors_bench.cpp)
target_include_directories(globe-grid-vector-bench PRIVATE src/render)
target_link_libraries(globe-grid-vector-bench PRIVATE globe_core globe_clock_posix)

find_package(Python3 COMPONENTS Interpreter)
find_package(Git QUIET)
if(Python3_FOUND)
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/embedded_atlas.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
            ${CMAKE_SOURCE_DIR}/data/atlas.gatl ${CMAKE_BINARY_DIR}/embedded_atlas.cpp
    DEPENDS ${CMAKE_SOURCE_DIR}/data/atlas.gatl ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
    COMMENT "Embedding data/atlas.gatl")
  add_library(globe_embedded_atlas ${CMAKE_BINARY_DIR}/embedded_atlas.cpp)
  target_link_libraries(globe_embedded_atlas PUBLIC globe_core)

  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/embedded_elevation.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
            ${CMAKE_SOURCE_DIR}/data/elevation-1deg.gelv ${CMAKE_BINARY_DIR}/embedded_elevation.cpp Elevation
    DEPENDS ${CMAKE_SOURCE_DIR}/data/elevation-1deg.gelv ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py)
  add_library(globe_embedded_elevation ${CMAKE_BINARY_DIR}/embedded_elevation.cpp)
  target_link_libraries(globe_embedded_elevation PUBLIC globe_core)

  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/embedded_landclasses.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
      ${CMAKE_SOURCE_DIR}/data/landclasses-1deg.ggrd ${CMAKE_BINARY_DIR}/embedded_landclasses.cpp Landclasses
    DEPENDS data/landclasses-1deg.ggrd tools/embed_atlas.py)
  add_library(globe_embedded_landclasses ${CMAKE_BINARY_DIR}/embedded_landclasses.cpp)
  target_link_libraries(globe_embedded_landclasses PUBLIC globe_core)
  target_link_libraries(globe_platform_common PUBLIC globe_embedded_landclasses)

  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/embedded_countries.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
      ${CMAKE_SOURCE_DIR}/data/countries.gpol ${CMAKE_BINARY_DIR}/embedded_countries.cpp Countries
    DEPENDS data/countries.gpol tools/embed_atlas.py)
  add_library(globe_embedded_countries ${CMAKE_BINARY_DIR}/embedded_countries.cpp)
  target_link_libraries(globe_embedded_countries PUBLIC globe_core)

  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/embedded_places.cpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_atlas.py
      ${CMAKE_SOURCE_DIR}/data/cities.gplc ${CMAKE_BINARY_DIR}/embedded_places.cpp Places
    DEPENDS data/cities.gplc tools/embed_atlas.py)
  add_library(globe_embedded_places ${CMAKE_BINARY_DIR}/embedded_places.cpp)
  target_link_libraries(globe_embedded_places PUBLIC globe_core)

  add_executable(globe-bench src/platform/bench/bench.cpp)
  target_link_libraries(globe-bench PRIVATE globe_embedded_atlas globe_embedded_elevation globe_platform_common
                                            globe_clock_posix)
  target_compile_options(globe-bench PRIVATE -Wall -Wextra -Wpedantic)

  add_executable(globe-line-layer-bench src/platform/bench/line_layer_bench.cpp)
  target_link_libraries(globe-line-layer-bench PRIVATE globe_embedded_atlas globe_embedded_elevation
      globe_embedded_landclasses globe_platform_common globe_clock_posix)

  add_executable(globe-zoom-bench src/platform/bench/zoom_bench.cpp)
  target_link_libraries(globe-zoom-bench PRIVATE globe_embedded_atlas globe_platform_common globe_clock_posix)

  add_executable(globe-landclass-bench src/platform/bench/landclass_bench.cpp)
  target_link_libraries(globe-landclass-bench PRIVATE globe_embedded_atlas globe_embedded_elevation
      globe_embedded_landclasses globe_platform_common globe_clock_posix)

  add_executable(globe-moving-base-bench src/platform/bench/moving_base_bench.cpp)
  target_include_directories(globe-moving-base-bench PRIVATE src/platform/common)
  target_link_libraries(globe-moving-base-bench PRIVATE globe_embedded_elevation globe_clock_posix)
  target_compile_options(globe-moving-base-bench PRIVATE -Wall -Wextra -Wpedantic)

  add_executable(globe-shade-bench src/platform/bench/shade_bench.cpp)
  target_link_libraries(globe-shade-bench PRIVATE globe_embedded_elevation globe_platform_common globe_clock_posix)
  target_compile_options(globe-shade-bench PRIVATE -Wall -Wextra -Wpedantic)

  add_executable(globe-refine-profile src/platform/bench/refine_profile.cpp)
  target_include_directories(globe-refine-profile PRIVATE src/platform/common)
  target_link_libraries(globe-refine-profile PRIVATE globe_embedded_atlas globe_embedded_elevation
                                                      globe_platform_common globe_clock_posix)
  target_compile_options(globe-refine-profile PRIVATE -Wall -Wextra -Wpedantic)
endif()

find_package(X11)
if(X11_FOUND AND TARGET globe_embedded_atlas)
  add_executable(poodle-earth-x11 src/platform/x11/main.cpp src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
  add_custom_target(x11_build_revision
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/build_revision.hpp"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/write-build-revision.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/build_revision.hpp"
    VERBATIM)
  add_dependencies(poodle-earth-x11 x11_build_revision)
  target_include_directories(poodle-earth-x11 PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(poodle-earth-x11 PRIVATE globe_embedded_places globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
                                          globe_clock_posix ${X11_LIBRARIES})
  target_compile_options(poodle-earth-x11 PRIVATE -Wall -Wextra -Wpedantic)
  # The Unix command is poodle-earth; the target keeps the -x11 suffix to name the frontend.
  set_target_properties(poodle-earth-x11 PROPERTIES OUTPUT_NAME poodle-earth)

  # The executable embeds its atlas and elevation data, so it needs no data files at run time.
  # Only the notices that must accompany it are installed.
  include(GNUInstallDirs) # docs default to share/doc/${PROJECT_NAME}, i.e. share/doc/poodle-earth
  install(TARGETS poodle-earth-x11 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES LICENSE README.md data/DATA-CREDITS.txt data/LANDCLASS-NOTICE.txt
          DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()

if(GLOBE_SANITIZE)
  target_compile_options(globe_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(globe_core PUBLIC -fsanitize=address,undefined)
endif()

if(GLOBE_BUILD_TESTS)
  add_executable(test_line_layer tests/test_line_layer.cpp)
  target_link_libraries(test_line_layer PRIVATE globe_core)
  add_test(NAME line_layer COMMAND test_line_layer)
  add_executable(test_zoom tests/test_zoom.cpp)
  target_link_libraries(test_zoom PRIVATE globe_core)
  add_test(NAME zoom COMMAND test_zoom)
  set_tests_properties(zoom PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  set_tests_properties(line_layer PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  add_executable(test_refine_outcome tests/test_refine_outcome.cpp)
  target_link_libraries(test_refine_outcome PRIVATE globe_core)
  target_compile_options(test_refine_outcome PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME refine_outcome COMMAND test_refine_outcome)
  set_tests_properties(refine_outcome PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  add_executable(test_landclasses tests/test_landclasses.cpp)
  target_link_libraries(test_landclasses PRIVATE globe_core)
  add_test(NAME landclasses COMMAND test_landclasses)
  set_tests_properties(landclasses PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  enable_testing()
  # Portable accounting tests are also independently buildable without the full runtime.
  add_subdirectory(atlas/research/ledger)
  if(Python3_FOUND)
    add_test(NAME g4_bench_runner COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_g4_bench.py)
    add_test(NAME slow_volume_model COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_SOURCE_DIR}/atlas/research/test_slow_volume_model.py)
    add_test(NAME compression_bench COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_compression_bench.py)
    add_test(NAME split_license COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_split_license.py)
    add_test(NAME macbinary_rename COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_macbinary_rename.py)
    add_test(NAME floppy_report COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_floppy_report.py)
    add_test(NAME place_builder COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_place_builder.py)
    add_test(NAME geographic_delta COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_geographic_delta.py)
    add_test(NAME country_builder COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_country_builder.py)
    add_test(NAME atlas_enrichment_tools
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/atlas/research/test_enrichment_tools.py)
    add_test(NAME landclass_builder COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_landclass_builder.py)
    add_test(NAME lakes_builder COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_lakes_builder.py)
    add_test(NAME elevation_builder COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_elevation_builder.py)
    add_test(NAME atlas_builder
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_atlas_builder.py)
    # Atlas production checks that need only the standard library and committed files.
    foreach(name audit catalog concordance country_selection inventory reproduce_packs reviews
                 role_selection selection)
      add_test(NAME atlas_research_${name}
               COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/atlas/research/test_${name}.py)
    endforeach()
  endif()
  if(Python3_Interpreter_FOUND)
    add_test(NAME atlas_coverage_tools
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/atlas/research/test_coverage_tools.py)
    add_test(NAME atlas_capital_candidates
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/atlas/research/test_capital_candidates.py)
    add_test(NAME strings_generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_strings.py --check)
    add_test(NAME x11_acceptance_harness
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_acceptance_harness.py)
    set_tests_properties(x11_acceptance_harness PROPERTIES TIMEOUT 30)
  endif()
  # One name a line, in alphabetical order, so that two branches can each add a test.
  foreach(name
      app
      atlas
      bytes
      card_text
      click_contract
      compass_overlay
      controls
      countries
      daynight
      elevation
      find
      font_roles
      framebuffer
      highlight
      hover_name
      label_cache
      label_layout
      looks
      map_names
      measure
      menus
      overlays
      place_selection
      places
      projection
      render
      scale_overlay
      scene_ledger
      shaded
      steady_alloc
      strings
      toolbar
      trackball
      workspace
      wrap
  )
    add_executable(test_${name} tests/test_${name}.cpp)
    target_link_libraries(test_${name} PRIVATE globe_core)
    target_compile_options(test_${name} PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME ${name} COMMAND test_${name} ${CMAKE_SOURCE_DIR})
    set_tests_properties(${name} PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  endforeach()
  target_link_libraries(test_map_names PRIVATE globe_embedded_places globe_embedded_countries)
  # The settled frame does not depend on step sizes or on what was drawn before it (#256).
  add_executable(test_settle_history tests/test_settle_history.cpp)
  target_link_libraries(test_settle_history PRIVATE globe_embedded_places globe_embedded_atlas
    globe_embedded_elevation globe_platform_common globe_core)
  target_compile_options(test_settle_history PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME settle_history COMMAND test_settle_history)
  # The terrain program's ocean-skip comparisons take most of its time, so CTest runs its groups
  # separately (`ctest -R '^terrain'` runs them all; the program with no group runs them all too).
  add_executable(test_terrain tests/test_terrain.cpp)
  target_link_libraries(test_terrain PRIVATE globe_core)
  target_compile_options(test_terrain PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME terrain COMMAND test_terrain ${CMAKE_SOURCE_DIR} cases)
  add_test(NAME terrain_ocean_coarse COMMAND test_terrain ${CMAKE_SOURCE_DIR} ocean-coarse)
  set(terrain_tests terrain terrain_ocean_coarse)
  set(ocean_blocks 4)
  math(EXPR last_ocean_block "${ocean_blocks} - 1")
  foreach(block RANGE ${last_ocean_block})
    add_test(NAME terrain_ocean_real_${block}
             COMMAND test_terrain ${CMAKE_SOURCE_DIR} ocean-real ${block} ${ocean_blocks})
    list(APPEND terrain_tests terrain_ocean_real_${block})
  endforeach()
  set_tests_properties(${terrain_tests} PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  add_executable(test_version tests/test_version.cpp)
  target_include_directories(test_version PRIVATE include)
  target_compile_options(test_version PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME version COMMAND test_version "${PROJECT_VERSION}")
  target_include_directories(test_terrain PRIVATE src/render)
  # Tests of the platform-neutral helpers (frame_stats also needs the POSIX clock).
  foreach(name
      classic_present
      classic_wait
      classic_window_fit
      cli
      elevation_packs
      frame_stats
      lifecycle
      pascal_title
      pixel_format
      retained_frame
      timing_log
      timing_title
      trace_replay
      trace_script
      wall_clock
      window_check
  )
    add_executable(test_${name} tests/test_${name}.cpp)
    target_link_libraries(test_${name} PRIVATE globe_platform_common globe_clock_posix)
    target_compile_options(test_${name} PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME ${name} COMMAND test_${name} ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
  endforeach()
  if(Python3_FOUND)
    # The host report reads a log written by the Classic formatter itself (#254).
    add_test(NAME classic_timing_report COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_SOURCE_DIR}/tests/test_classic_timing_report.py $<TARGET_FILE:test_timing_log>
      $<TARGET_FILE:test_trace_replay>)
    add_test(NAME classic_window_check COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_SOURCE_DIR}/tests/test_classic_window_check.py)
    add_test(NAME classic_names_cost COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_SOURCE_DIR}/tests/test_classic_names_cost.py $<TARGET_FILE:test_trace_replay>)
    # One trace has one outcome, whichever front end replays it (#381).
    add_executable(replay_outcome tests/replay_outcome.cpp)
    target_link_libraries(replay_outcome PRIVATE globe_platform_common globe_embedded_countries
      globe_embedded_elevation globe_embedded_places)
    target_compile_options(replay_outcome PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME replay_outcome COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_SOURCE_DIR}/tests/test_replay_outcome.py $<TARGET_FILE:replay_outcome> host
      $<TARGET_FILE:test_trace_replay>)
    if(Git_FOUND)
      add_test(NAME classic_kit COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_SOURCE_DIR}/tests/test_classic_kit.py $<TARGET_FILE:test_trace_replay>)
    endif()
  endif()
  if(TARGET globe-bench AND Python3_FOUND)
    add_test(NAME bench_memory COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_bench_memory.py
      $<TARGET_FILE:globe-bench> ${CMAKE_SOURCE_DIR})
    add_test(NAME progressive COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_progressive.py
      $<TARGET_FILE:globe-bench> ${CMAKE_SOURCE_DIR}/data/elevation-0.5deg.gelv)
  endif()
  # tests/run_checked.py requires exit status 0 before checking output; ctest's
  # PASS_REGULAR_EXPRESSION would ignore the status (#277).
  set(RUN_CHECKED ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/run_checked.py)
  if(Python3_FOUND)
    add_test(NAME run_checked COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_run_checked.py)
  endif()
  if(TARGET poodle-earth-x11)
    add_test(NAME x11_version COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY
             ${RUN_CHECKED} --regex "poodle-earth ${PROJECT_VERSION} [(]build " --
             $<TARGET_FILE:poodle-earth-x11> --version)
    add_test(NAME x11_help COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY
             ${RUN_CHECKED} --regex "Usage: poodle-earth" -- $<TARGET_FILE:poodle-earth-x11> --help)
    # tests/xvfb_run.py gives every graphical test its own server, so they can run in parallel.
    find_program(XVFB Xvfb)
    find_program(XAUTH xauth)
    if(XVFB AND XAUTH)
      set(XVFB_COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/xvfb_run.py)
      add_test(NAME xvfb_run COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_xvfb_run.py)
      set_tests_properties(xvfb_run PROPERTIES TIMEOUT 90 LABELS display)
      add_executable(x11_acceptance_adapter tests/x11_acceptance_adapter.cpp)
      target_include_directories(x11_acceptance_adapter PRIVATE ${X11_INCLUDE_DIR})
      target_link_libraries(x11_acceptance_adapter PRIVATE ${X11_LIBRARIES})
      add_test(NAME x11_acceptance
        COMMAND ${XVFB_COMMAND} --log ${CMAKE_BINARY_DIR}/x11-acceptance-xvfb.log
                --screen 1000x700x24 --
                ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_acceptance.py
                $<TARGET_FILE:poodle-earth-x11> $<TARGET_FILE:x11_acceptance_adapter>
                ${CMAKE_BINARY_DIR}/x11-acceptance)
      set_tests_properties(x11_acceptance PROPERTIES TIMEOUT 90
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
      # Smoke tests against a private virtual X server at both common depths. trace1 includes a
      # resize, so the buffer-recreation path runs too.
      foreach(depth 24 16)
        add_test(NAME x11_smoke_${depth}
                 COMMAND ${XVFB_COMMAND} --screen 800x600x${depth} --
                         ${RUN_CHECKED} --json-int frames 100 199 -- $<TARGET_FILE:poodle-earth-x11>
                         --size 160x120 --strict-script --script ${CMAKE_SOURCE_DIR}/tests/data/trace1.txt
                         --exit-when-done --stats)
        set_tests_properties(x11_smoke_${depth} PROPERTIES TIMEOUT 120)
      endforeach()
      # Drag-frame country names are chosen every fourth frame by default (#346, owner decision
      # 2026-12-23): the CI trace's drag reattaches names between selections. Cadence 1 is the
      # control: it selects on every drag frame and never reattaches.
      add_test(NAME x11_drag_cadence_default
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
                       ${RUN_CHECKED} --json-int drag_label_cadence 4 4 --json-int drag_label_reattaches 1 1000000
                       -- $<TARGET_FILE:poodle-earth-x11> --size 160x120 --strict-script
                       --script ${CMAKE_SOURCE_DIR}/tests/data/trace1.txt --exit-when-done --stats)
      add_test(NAME x11_drag_cadence_one
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
                       ${RUN_CHECKED} --json-int drag_label_cadence 1 1 --json-int drag_label_reattaches 0 0
                       -- $<TARGET_FILE:poodle-earth-x11> --size 160x120 --drag-label-cadence 1 --strict-script
                       --script ${CMAKE_SOURCE_DIR}/tests/data/trace1.txt --exit-when-done --stats)
      set_tests_properties(x11_drag_cadence_default x11_drag_cadence_one PROPERTIES TIMEOUT 120)
      foreach(depth 24 16)
        add_test(NAME x11_pixels_${depth}
                 COMMAND ${XVFB_COMMAND} --screen 800x600x${depth} --
                         ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_pixels.py ${depth}
                         $<TARGET_FILE:poodle-earth-x11> --size 161x121
                         --strict-script --script ${CMAKE_SOURCE_DIR}/tests/data/trace1.txt
                         --exit-when-done --verify-pixels --stats)
        set_tests_properties(x11_pixels_${depth} PROPERTIES TIMEOUT 120)
      endforeach()
      add_executable(test_x11_approved_repaint tests/test_x11_approved_repaint.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      # It compiles main.cpp, which includes the generated build_revision.hpp (#289).
      add_dependencies(test_x11_approved_repaint x11_build_revision)
      target_include_directories(test_x11_approved_repaint PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_approved_repaint PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_approved_repaint PRIVATE -Wall -Wextra -Wpedantic)
      foreach(depth 24 16)
        add_test(NAME x11_approved_repaint_${depth}
                 COMMAND ${XVFB_COMMAND} --screen 800x600x${depth} -- $<TARGET_FILE:test_x11_approved_repaint>)
        set_tests_properties(x11_approved_repaint_${depth} PROPERTIES TIMEOUT 120)
        add_test(NAME x11_held_toggles_${depth}
                 COMMAND ${XVFB_COMMAND} --screen 800x600x${depth} -- $<TARGET_FILE:test_x11_approved_repaint> held-toggles)
        set_tests_properties(x11_held_toggles_${depth} PROPERTIES TIMEOUT 120)
      endforeach()
      # The X11 adapter counts a refused terrain job and recovers from it (#266).
      add_executable(test_x11_terrain_refusal tests/test_x11_terrain_refusal.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_terrain_refusal x11_build_revision)
      target_include_directories(test_x11_terrain_refusal PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_terrain_refusal PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_terrain_refusal PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_terrain_refusal
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_terrain_refusal>)
      set_tests_properties(x11_terrain_refusal PROPERTIES TIMEOUT 120)
      # A redraw of the view already on screen keeps its names and city dots (#256).
      add_executable(test_x11_same_view tests/test_x11_same_view.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_same_view x11_build_revision)
      target_include_directories(test_x11_same_view PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_same_view PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_same_view PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_same_view
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_same_view>)
      set_tests_properties(x11_same_view PROPERTIES TIMEOUT 120)
      # A name typed before the server has given Find the focus (#393).
      add_executable(test_x11_find_typing tests/test_x11_find_typing.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_find_typing x11_build_revision)
      target_include_directories(test_x11_find_typing PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_find_typing PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_find_typing PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_find_typing COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_find_typing>)
      set_tests_properties(x11_find_typing PROPERTIES TIMEOUT 60)
      add_executable(test_x11_find tests/test_x11_find.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_find x11_build_revision)
      target_include_directories(test_x11_find PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_find PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_find PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_find COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_find>)
      set_tests_properties(x11_find PROPERTIES TIMEOUT 60)
      # Events queued behind a busy turn mean the same as events handled one at a time.
      add_executable(test_x11_event_order tests/test_x11_event_order.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_event_order x11_build_revision)
      target_include_directories(test_x11_event_order PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_event_order PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_event_order PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_event_order COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_event_order>)
      set_tests_properties(x11_event_order PROPERTIES TIMEOUT 60)
      # What a key press does and must not do: nothing quits or acts by accident.
      add_executable(test_x11_keys tests/test_x11_keys.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_keys x11_build_revision)
      target_include_directories(test_x11_keys PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_keys PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_keys PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_keys COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_keys>)
      set_tests_properties(x11_keys PROPERTIES TIMEOUT 60)
      # The adapter over generated input: nothing stale is shown, whatever arrives in between (#256).
      add_executable(test_x11_lifecycle tests/test_x11_lifecycle.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_lifecycle x11_build_revision)
      target_include_directories(test_x11_lifecycle PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_lifecycle PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_lifecycle PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_lifecycle COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_lifecycle>)
      set_tests_properties(x11_lifecycle PROPERTIES TIMEOUT 120)
      # Failure injection is confined to this test executable, using linker wrapping.
      include(CheckLinkerFlag)
      check_linker_flag(CXX "LINKER:--wrap=XCreateImage,--wrap=malloc" GLOBE_LINKER_WRAP)
      if(GLOBE_LINKER_WRAP)
        add_executable(test_x11_resize tests/test_x11_resize.cpp
          src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp
          src/platform/x11/role_fonts.cpp)
        add_dependencies(test_x11_resize x11_build_revision)
        target_include_directories(test_x11_resize PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(test_x11_resize PRIVATE globe_embedded_places
          globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
          globe_clock_posix ${X11_LIBRARIES})
        target_link_options(test_x11_resize PRIVATE "LINKER:--wrap=XCreateImage,--wrap=malloc")
        target_compile_options(test_x11_resize PRIVATE -Wall -Wextra -Wpedantic)
        add_test(NAME x11_resize COMMAND ${XVFB_COMMAND} --screen 1024x768x24 --
          $<TARGET_FILE:test_x11_resize>)
        set_tests_properties(x11_resize PROPERTIES TIMEOUT 30)
      endif()
      # The window goes from one complete picture to the next (#457). XCreatePixmap is wrapped to
      # make the server refuse the off-screen pixmap, and time to hold night shading still.
      check_linker_flag(CXX "LINKER:--wrap=XCreatePixmap,--wrap=XFreePixmap,--wrap=time" GLOBE_LINKER_WRAP_PIXMAP)
      if(GLOBE_LINKER_WRAP_PIXMAP)
        add_executable(test_x11_presentation tests/test_x11_presentation.cpp
          src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp
          src/platform/x11/role_fonts.cpp)
        add_dependencies(test_x11_presentation x11_build_revision)
        target_include_directories(test_x11_presentation PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(test_x11_presentation PRIVATE globe_embedded_places
          globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
          globe_clock_posix ${X11_LIBRARIES})
        target_link_options(test_x11_presentation PRIVATE "LINKER:--wrap=XCreatePixmap,--wrap=XFreePixmap,--wrap=time")
        target_compile_options(test_x11_presentation PRIVATE -Wall -Wextra -Wpedantic)
        foreach(depth 24 16)
          add_test(NAME x11_presentation_${depth}
                   COMMAND ${XVFB_COMMAND} --screen 1024x768x${depth} -- $<TARGET_FILE:test_x11_presentation>)
          set_tests_properties(x11_presentation_${depth} PROPERTIES TIMEOUT 120)
        endforeach()
      endif()
      add_executable(test_x11_toolbar tests/test_x11_toolbar.cpp)
      target_include_directories(test_x11_toolbar PRIVATE ${X11_INCLUDE_DIR})
      target_link_libraries(test_x11_toolbar PRIVATE globe_core ${X11_LIBRARIES})
      add_test(NAME x11_toolbar COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
               $<TARGET_FILE:test_x11_toolbar> $<TARGET_FILE:poodle-earth-x11>)
      set_tests_properties(x11_toolbar PROPERTIES TIMEOUT 20)
      add_test(NAME x11_repaint COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
               $<TARGET_FILE:test_x11_toolbar> $<TARGET_FILE:poodle-earth-x11> repaint)
      set_tests_properties(x11_repaint PROPERTIES TIMEOUT 20)
      add_executable(test_x11_country_names tests/test_x11_country_names.cpp)
      target_include_directories(test_x11_country_names PRIVATE ${X11_INCLUDE_DIR})
      target_link_libraries(test_x11_country_names PRIVATE globe_core ${X11_LIBRARIES})
      add_test(NAME x11_country_names COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
               $<TARGET_FILE:test_x11_country_names> $<TARGET_FILE:poodle-earth-x11>)
      set_tests_properties(x11_country_names PROPERTIES TIMEOUT 20)
      add_executable(test_x11_label_fonts tests/test_x11_label_fonts.cpp)
      target_include_directories(test_x11_label_fonts PRIVATE ${X11_INCLUDE_DIR} ${CMAKE_SOURCE_DIR}/src/platform/x11)
      target_link_libraries(test_x11_label_fonts PRIVATE globe_core ${X11_LIBRARIES})
      add_test(NAME x11_label_fonts COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
               $<TARGET_FILE:test_x11_label_fonts> $<TARGET_FILE:poodle-earth-x11> ${CMAKE_SOURCE_DIR})
      set_tests_properties(x11_label_fonts PROPERTIES TIMEOUT 60)
      add_executable(test_x11_role_fonts tests/test_x11_role_fonts.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp
        src/platform/x11/role_fonts.cpp)
      target_include_directories(test_x11_role_fonts PRIVATE ${X11_INCLUDE_DIR} ${CMAKE_SOURCE_DIR}/src/platform/x11)
      target_link_libraries(test_x11_role_fonts PRIVATE globe_core ${X11_LIBRARIES})
      add_test(NAME x11_role_fonts COMMAND ${XVFB_COMMAND} --screen 800x600x24 -- $<TARGET_FILE:test_x11_role_fonts>)
      set_tests_properties(x11_role_fonts PROPERTIES TIMEOUT 60)
      add_executable(test_x11_hover_name tests/test_x11_hover_name.cpp)
      target_include_directories(test_x11_hover_name PRIVATE ${X11_INCLUDE_DIR})
      target_link_libraries(test_x11_hover_name PRIVATE globe_core ${X11_LIBRARIES})
      add_test(NAME x11_hover_name COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
               $<TARGET_FILE:test_x11_hover_name> $<TARGET_FILE:poodle-earth-x11> ${CMAKE_SOURCE_DIR})
      set_tests_properties(x11_hover_name PROPERTIES TIMEOUT 60)
      add_executable(test_x11_hover_state tests/test_x11_hover_state.cpp
        src/platform/x11/info_window.cpp src/platform/x11/find_window.cpp src/platform/x11/style_window.cpp src/platform/x11/prefs_pane.cpp
        src/platform/x11/role_fonts.cpp)
      add_dependencies(test_x11_hover_state x11_build_revision)
      target_include_directories(test_x11_hover_state PRIVATE ${X11_INCLUDE_DIR} "${CMAKE_CURRENT_BINARY_DIR}")
      target_link_libraries(test_x11_hover_state PRIVATE globe_embedded_places
        globe_embedded_countries globe_embedded_atlas globe_embedded_elevation globe_platform_common
        globe_clock_posix ${X11_LIBRARIES})
      target_compile_options(test_x11_hover_state PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME x11_hover_state COMMAND ${XVFB_COMMAND} --screen 1024x768x24 --
        $<TARGET_FILE:test_x11_hover_state>)
      set_tests_properties(x11_hover_state PROPERTIES TIMEOUT 30)
      # A click and window exposes resend pixels; they never render or restart refinement.
      add_test(NAME x11_click
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
                       ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_click.py
                       $<TARGET_FILE:poodle-earth-x11>
                       --size 160x120 --strict-script --script ${CMAKE_SOURCE_DIR}/tests/data/click_expose.txt
                       --exit-when-done --verify-pixels --stats)
      set_tests_properties(x11_click PROPERTIES TIMEOUT 60)
      add_test(NAME x11_zoom COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
        ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_zoom.py $<TARGET_FILE:poodle-earth-x11>
        ${CMAKE_SOURCE_DIR}/tests/data)
      set_tests_properties(x11_zoom PROPERTIES TIMEOUT 120)
      add_test(NAME x11_progressive COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
        ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_progressive.py $<TARGET_FILE:poodle-earth-x11>
        ${CMAKE_SOURCE_DIR}/data/elevation-0.5deg.gelv)
      set_tests_properties(x11_progressive PROPERTIES TIMEOUT 120)
      add_test(NAME x11_outcome COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
        ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_replay_outcome.py $<TARGET_FILE:replay_outcome>
        x11 $<TARGET_FILE:poodle-earth-x11>)
      set_tests_properties(x11_outcome PROPERTIES TIMEOUT 180)
      # Nothing may be drawn while the window sits idle.
      add_test(NAME x11_idle
               COMMAND ${XVFB_COMMAND} --screen 800x600x24 --
                       ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_x11_wakes.py
                       $<TARGET_FILE:poodle-earth-x11>
                       --size 160x120 --strict-script --script ${CMAKE_SOURCE_DIR}/tests/data/trace1.txt
                       --idle-seconds 2 --verify-pixels --stats)
      set_tests_properties(x11_idle PROPERTIES TIMEOUT 120)
    endif()
  endif()
  if(TARGET globe-bench)
    add_test(NAME bench_refine COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_refine.py
             $<TARGET_FILE:globe-bench> --strict --refine --repeat 2 ${CMAKE_SOURCE_DIR}/tests/data/bench_drag.txt)
    add_test(NAME bench_smoke COMMAND globe-bench --strict --repeat 1 --size 320x240
             ${CMAKE_SOURCE_DIR}/tests/data/bench_drag.txt)
  endif()

  # Tests whose result depends on elapsed wall-clock time (fixed waits, dwell timing, process
  # start-up deadlines, turn-time or idle-CPU bounds). CTest runs them with nothing else.
  set(wallclock_tests x11_acceptance_harness)
  if(XVFB_COMMAND)
    list(APPEND wallclock_tests x11_toolbar x11_repaint x11_country_names x11_hover_name x11_idle
         x11_progressive)
  endif()
  if(TEST x11_acceptance_harness)
    set_tests_properties(${wallclock_tests} PROPERTIES RUN_SERIAL TRUE LABELS wallclock)
  endif()
  # `ctest -L display` selects the tests that start an X server.
  if(XVFB_COMMAND)
    get_property(all_tests DIRECTORY PROPERTY TESTS)
    foreach(name ${all_tests})
      if(name MATCHES "^x11_" AND NOT name MATCHES "^x11_(version|help|acceptance_harness)$")
        set_property(TEST ${name} APPEND PROPERTY LABELS display)
      endif()
    endforeach()
  endif()
endif()

# GL-29 prototype: compressed grid and point decoders, a bench and a test. Not used by any front end.
add_library(globe_codec src/data/point_codec.cpp)
target_link_libraries(globe_codec PUBLIC globe_core)
target_compile_options(globe_codec PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(GLOBE_COVERAGE)
  foreach(target globe_core globe_codec)
    target_compile_options(${target} PRIVATE --coverage)
    target_link_options(${target} PUBLIC --coverage)
  endforeach()
endif()
add_executable(globe-codec-bench src/platform/bench/codec_bench.cpp)
target_link_libraries(globe-codec-bench PRIVATE globe_codec globe_clock_posix)
if(GLOBE_BUILD_TESTS)
  add_executable(test_codec tests/test_codec.cpp)
  target_link_libraries(test_codec PRIVATE globe_codec)
  target_compile_options(test_codec PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME codec COMMAND test_codec ${CMAKE_SOURCE_DIR})
  set_tests_properties(codec PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
