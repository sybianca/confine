#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The engine and confine-render, without the tests tagged [slow]. Only libs/Catch2 is required, no JUCE.
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build/quick -G Ninja -DCMAKE_BUILD_TYPE=Release -DCONFINE_BUILD_PLUGIN=OFF
cmake --build build/quick --parallel 4
ctest --test-dir build/quick --parallel 4 --output-on-failure --no-tests=error -LE '^slow$'
