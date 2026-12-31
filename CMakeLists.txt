# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.22)

project(Confine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CONFINE_BUILD_PLUGIN "Build the VST3, AU and CLAP plug-ins, and their tests" ON)
if(CONFINE_BUILD_PLUGIN)
  add_subdirectory(libs/JUCE)
  add_subdirectory(libs/clap-juce-extensions)
endif()

include(cmake/ConfineWarnings.cmake)

add_subdirectory(engine)
add_subdirectory(tools/confine-render)
if(CONFINE_BUILD_PLUGIN)
  add_subdirectory(ui)
  add_subdirectory(plugin)
endif()
# Local load measurement, never part of the default build or of CI (ADR 0014).
if(APPLE)
  add_subdirectory(tools/confine-bench EXCLUDE_FROM_ALL)
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
