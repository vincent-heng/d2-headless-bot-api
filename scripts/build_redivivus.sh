#!/bin/bash
# Builds the pinned Redivivus server library (Linux / WSL Ubuntu, needs clang lld cmake ninja-build).
# Takes about 6 minutes on 16 cores. Do not pass -DCMAKE_BUILD_TYPE=Release: -O3 fails at link on this commit.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RV=${REDIVIVUS_SRC:-$ROOT/third_party/redivivus}
if [ ! -f "$RV/CMakeLists.txt" ]; then
  echo "Redivivus source missing at $RV. Run: git submodule update --init" >&2; exit 1
fi
cmake -S "$RV" -B "$RV/build-linux" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$RV/cmake/linux-clang.cmake" -DREDIVIVUS_SERVER=ON
ninja -C "$RV/build-linux" redivivus_server_static
ls -la "$RV/build-linux/libredivivus_server.a"
