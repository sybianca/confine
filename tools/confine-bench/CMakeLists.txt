# SPDX-License-Identifier: AGPL-3.0-only
# cmake --build build/macos-release --target confine-bench
add_executable(confine-bench Main.cpp)
target_link_libraries(confine-bench PRIVATE confine_engine)
confine_enable_warnings(confine-bench)
