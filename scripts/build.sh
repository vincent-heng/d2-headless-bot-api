#!/bin/bash
# Builds bot_api, the example bot and the recorder into ./build (Linux / WSL Ubuntu).
# Needs the pinned Redivivus library (scripts/build_redivivus.sh). Override: REDIVIVUS_SRC, REDIVIVUS_BUILD.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RV=${REDIVIVUS_SRC:-$ROOT/third_party/redivivus}
RB=${REDIVIVUS_BUILD:-$RV/build-linux}
LIB=$RB/libredivivus_server.a
[ -f "$LIB" ] || { echo "missing $LIB: run scripts/build_redivivus.sh first" >&2; exit 1; }
OUT=$ROOT/build; mkdir -p "$OUT"; cd "$OUT"
# bot_api.cpp includes engine headers, so it is compiled with the exact flags of the engine's own ServerApi.cpp rule.
CMD=$(cd "$RB" && ninja -t commands redivivus_server_objs | grep 'ServerApi.cpp' | head -1)
FLAGS=$(echo "$CMD" | sed -E 's# -MD -MT [^ ]+ -MF [^ ]+##; s# -o [^ ]+##; s# -c [^ ]+##')
eval "$FLAGS -I$RV -I$ROOT/src -c $ROOT/src/bot_api.cpp -o bot_api.o"
CXX="clang++ -std=c++17 -O1 -g -I$ROOT/src -I$ROOT/examples -I$RV/Redivivus/Server/include"
$CXX -c "$ROOT/src/bot_actions.cpp" -o bot_actions.o
$CXX -c "$ROOT/examples/simple_bot.cpp" -o simple_bot.o
$CXX -c "$ROOT/recorder/recorder.cpp" -o recorder.o
LINK="-lstdc++ -lm -lpthread -ldl"
clang++ simple_bot.o bot_actions.o bot_api.o "$LIB" $LINK -o simple_bot
clang++ recorder.o bot_actions.o bot_api.o "$LIB" $LINK -o recorder_bot
ls -la simple_bot recorder_bot
