# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
cmake_minimum_required(VERSION 3.20)
project(globe_os9 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
# OS 9 is the floppy release; the root build produces the full X11 release.
set(APP PoodleEarth)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(kind atlas elevation landclasses countries places)
  if(kind STREQUAL countries)
    set(DATA countries.gpol)
    set(TYPE Countries)
  elseif(kind STREQUAL places)
    set(DATA cities.gplc)
    set(TYPE Places)
  elseif(kind STREQUAL atlas)
    set(DATA atlas.gatl)
    set(TYPE Atlas)
  elseif(kind STREQUAL landclasses)
    set(DATA landclasses-1deg.ggrd)
    set(TYPE Landclasses)
  else()
    set(DATA elevation-1deg.gelv)
    set(TYPE Elevation)
  endif()
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/embedded_${kind}.cpp
    COMMAND ${Python3_EXECUTABLE} ${ROOT}/tools/embed_atlas.py ${ROOT}/data/${DATA}
      ${CMAKE_BINARY_DIR}/embedded_${kind}.cpp ${TYPE}
    DEPENDS ${ROOT}/tools/embed_atlas.py ${ROOT}/data/${DATA})
endforeach()
# Floppy payload: atlas, one-degree elevation, land classes, country polygons and 384 cities.
add_application(${APP} CREATOR PdlE
  ${ROOT}/src/platform/os9/main.cpp ${ROOT}/src/platform/os9/clock_os9.cpp
  ${ROOT}/src/platform/os9/sidebar.cpp
  ${ROOT}/src/platform/os9/role_fonts.cpp
  ${ROOT}/src/platform/os9/about_window.cpp
  ${ROOT}/src/platform/os9/scale_label.cpp
  ${ROOT}/src/platform/os9/prefs_window.cpp ${ROOT}/src/platform/os9/find_window.cpp
  ${ROOT}/src/platform/os9/menu_bar.cpp
  ${ROOT}/src/platform/common/pixel_format.cpp
  ${ROOT}/src/core/geometry.cpp ${ROOT}/src/core/projection.cpp ${ROOT}/src/core/trackball.cpp
  ${ROOT}/src/core/app.cpp ${ROOT}/src/core/controls.cpp ${ROOT}/src/core/countries.cpp ${ROOT}/src/core/places.cpp ${ROOT}/src/core/strings.cpp ${ROOT}/src/core/font_roles.cpp ${ROOT}/src/core/find.cpp
  ${ROOT}/src/data/grid_codec.cpp ${ROOT}/src/data/landclasses.cpp
  ${ROOT}/src/data/atlas.cpp ${ROOT}/src/data/elevation.cpp ${ROOT}/src/data/crc32.cpp
  ${ROOT}/src/data/countries.cpp ${ROOT}/src/data/places.cpp
  ${ROOT}/src/render/framebuffer.cpp ${ROOT}/src/render/raster.cpp
  ${ROOT}/src/render/render.cpp ${ROOT}/src/render/terrain.cpp ${ROOT}/src/render/places.cpp
  ${ROOT}/src/render/map_names.cpp
  ${ROOT}/src/render/highlight.cpp ${ROOT}/src/render/daynight.cpp ${ROOT}/src/render/measure.cpp
  ${ROOT}/src/render/overlays.cpp ${ROOT}/src/render/zoom.cpp ${ROOT}/src/render/shown_frame.cpp ${ROOT}/src/render/scale_overlay.cpp ${ROOT}/src/render/compass_overlay.cpp ${ROOT}/src/render/refine_runner.cpp
  ${ROOT}/src/render/label_layout.cpp
  ${CMAKE_BINARY_DIR}/embedded_landclasses.cpp ${CMAKE_BINARY_DIR}/embedded_countries.cpp
  ${CMAKE_BINARY_DIR}/embedded_places.cpp
  ${CMAKE_BINARY_DIR}/embedded_atlas.cpp ${CMAKE_BINARY_DIR}/embedded_elevation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/globe.r)
# Refresh the build hash even when rebuilding after HEAD moves without reconfiguring.
add_custom_target(os9_build_revision
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${ROOT}"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/build_revision.hpp"
    -P "${ROOT}/tools/write-build-revision.cmake"
  BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/build_revision.hpp"
  VERBATIM)
add_dependencies(${APP} os9_build_revision)
target_include_directories(${APP} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(${APP} PRIVATE GLOBE_FLOPPY=1)
# Measurement builds show the settle timing in the window title and append it to a log file beside
# the application (#254); release builds keep "Poodle Earth" and do not compile the log's writer.
# They also replay PoodleEarth-trace.txt from beside the application at launch, then quit (#381).
option(GLOBE_TIMING_TITLE "Show render timing in the OS 9 window title and log it beside the app" OFF)
set(GLOBE_DRAG_LABEL_CADENCE "4" CACHE STRING "Drag frames per country-name selection (#346; 1 = every frame)")
target_compile_definitions(${APP} PRIVATE GLOBE_DRAG_LABEL_CADENCE=${GLOBE_DRAG_LABEL_CADENCE})
set(GLOBE_DRAG_CITIES "0" CACHE STRING "Experiment (#346): 1 keeps city dots and names during a drag")
target_compile_definitions(${APP} PRIVATE GLOBE_DRAG_CITIES=${GLOBE_DRAG_CITIES})
set(GLOBE_NAME_TURNS "0,0,0" CACHE STRING "Experiment (#38): countries, cities and 0 or 1 (see main.cpp)")
target_compile_definitions(${APP} PRIVATE GLOBE_NAME_TURNS=${GLOBE_NAME_TURNS})
if(GLOBE_TIMING_TITLE)
  target_compile_definitions(${APP} PRIVATE GLOBE_TIMING_TITLE=1)
  target_sources(${APP} PRIVATE ${ROOT}/src/platform/os9/timing_log_file.cpp
    ${ROOT}/src/platform/os9/trace_replay_file.cpp ${ROOT}/src/platform/os9/window_reader.cpp
    ${ROOT}/src/core/trace.cpp)
endif()
target_include_directories(${APP} PRIVATE ${ROOT}/include ${ROOT}/src/platform/common)
target_compile_options(${APP} PRIVATE -Os -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti)
# Classic low-memory globals live at fixed small addresses (GetMBarHeight reads 0x0BAA). GCC's
# array-bounds check treats such addresses as null; this parameter only changes that warning
# heuristic, not the generated code.
target_compile_options(${APP} PRIVATE --param=min-pagesize=0)
# No AppearanceLib: required theme-cursor imports prevent startup on Mac OS 8.1.
