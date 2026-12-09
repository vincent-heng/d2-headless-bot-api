#!/bin/bash
# Builds the bot API, the example bot and the replay recorder into build/ (Linux or WSL).
# Needs the pinned Redivivus library: run scripts/build_redivivus.sh first.
# Overrides: REDIVIVUS_SRC, REDIVIVUS_BUILD (same meaning as in build_redivivus.sh), CXX (default clang++).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RV=${REDIVIVUS_SRC:-$ROOT/third_party/redivivus}
RB=${REDIVIVUS_BUILD:-$ROOT/build/redivivus}
CXX=${CXX:-clang++}
LIB=$RB/libredivivus_server.a
[ -f "$LIB" ] || { echo "missing $LIB: run scripts/build_redivivus.sh first" >&2; exit 1; }
OUT=$ROOT/build
mkdir -p "$OUT"
cd "$OUT"

# bot_api.cpp includes engine headers, so it is compiled with the exact command of the engine's own
# ServerApi.cpp rule (compiler, defines, include paths), minus its input, output and dependency flags.
COMMANDS=$(cd "$RB" && ninja -t commands redivivus_server_objs)
RULE=$(grep -m1 'ServerApi\.cpp' <<< "$COMMANDS" || true)
if [ -z "$RULE" ]; then
  echo "could not find the ServerApi.cpp compile rule in $RB: is it a build of the pinned Redivivus commit?" >&2
  exit 1
fi
ENGINE_CXX=$(echo "$RULE" | sed -E 's# -MD -MT [^ ]+ -MF [^ ]+##; s# -o [^ ]+##; s# -c [^ ]+##')
# The engine headers use offsetof on non-standard-layout types; those warnings are expected.
eval "$ENGINE_CXX -Wno-invalid-offsetof -I\"$RV\" -I\"$ROOT/src\" -c \"$ROOT/src/bot_api.cpp\" -o bot_api.o"

# Everything else only needs the public Redivivus server header.
FLAGS=(-std=c++17 -O1 -g -Wall -Wextra -I"$ROOT/src" -I"$ROOT/examples" -I"$ROOT/recorder" -I"$RV/Redivivus/Server/include")
for src in src/bot_actions.cpp src/bot_item_kind.cpp src/bot_levels.cpp src/bot_status.cpp examples/pathing.cpp examples/simple_bot.cpp examples/simple_bot_main.cpp \
           recorder/replay.cpp recorder/recorder.cpp; do
  "$CXX" "${FLAGS[@]}" -c "$ROOT/$src" -o "$(basename "${src%.cpp}").o"
done
API=(bot_api.o bot_actions.o bot_item_kind.o bot_levels.o bot_status.o)
LINK=("$LIB" -lstdc++ -lm -lpthread -ldl)
"$CXX" simple_bot_main.o simple_bot.o pathing.o "${API[@]}" "${LINK[@]}" -o simple_bot
"$CXX" recorder.o replay.o simple_bot.o pathing.o "${API[@]}" "${LINK[@]}" -o recorder_bot
ls -la simple_bot recorder_bot
