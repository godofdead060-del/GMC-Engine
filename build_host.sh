#!/usr/bin/env bash
set -euo pipefail
cmake -S . -B build -G Ninja \
  -DGMC_BUILD_TESTS=ON \
  -DGMC_BUILD_DESKTOP_EDITOR=ON \
  -DGMC_ENABLE_VULKAN=OFF
cmake --build build -j2
ctest --test-dir build --output-on-failure
