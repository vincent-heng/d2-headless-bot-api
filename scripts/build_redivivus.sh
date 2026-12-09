#!/bin/bash
# Builds the pinned Redivivus server library out of tree, into build/redivivus (Linux or WSL; needs
# clang, lld, cmake >= 3.20 and ninja). About 2 to 6 minutes on 16 cores, about 450 MB.
# Do not pass -DCMAKE_BUILD_TYPE=Release: -O3 fails at link on this commit.
# Overrides: REDIVIVUS_SRC (source checkout of the pinned commit), REDIVIVUS_BUILD (build folder).
# To share one build between several checkouts, point REDIVIVUS_SRC and REDIVIVUS_BUILD at it.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RV=${REDIVIVUS_SRC:-$ROOT/third_party/redivivus}
RB=${REDIVIVUS_BUILD:-$ROOT/build/redivivus}
if [ ! -f "$RV/CMakeLists.txt" ]; then
  echo "Redivivus source missing at $RV. Run: git submodule update --init --depth 1" >&2
  exit 1
fi
cmake -S "$RV" -B "$RB" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$RV/cmake/linux-clang.cmake" -DREDIVIVUS_SERVER=ON
ninja -C "$RB" redivivus_server_static
ls -la "$RB/libredivivus_server.a"
