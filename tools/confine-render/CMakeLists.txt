# SPDX-License-Identifier: AGPL-3.0-only
add_library(confine_render_lib STATIC WavIO.cpp WavIO.h Analysis.cpp Analysis.h Cli.cpp Cli.h)
target_include_directories(confine_render_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(confine_render_lib PUBLIC confine_engine)
confine_enable_warnings(confine_render_lib)

add_executable(confine-render main.cpp)
target_link_libraries(confine-render PRIVATE confine_render_lib)
confine_enable_warnings(confine-render)
