#!/bin/bash
# Builds the bot API, the example bot, the replay recorder, the scenario bots and the campaign bots into build/ (Linux or WSL).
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

# bot_api.cpp, bot_ext.cpp and bot_map.cpp include engine headers, so they are compiled with the exact command of the engine's own
# ServerApi.cpp rule (compiler, defines, include paths), minus its input, output and dependency flags.
COMMANDS=$(cd "$RB" && ninja -t commands redivivus_server_objs)
RULE=$(grep -m1 'ServerApi\.cpp' <<< "$COMMANDS" || true)
if [ -z "$RULE" ]; then
  echo "could not find the ServerApi.cpp compile rule in $RB: is it a build of the pinned Redivivus commit?" >&2
  exit 1
fi
ENGINE_CXX=$(echo "$RULE" | sed -E 's# -MD -MT [^ ]+ -MF [^ ]+##; s# -o [^ ]+##; s# -c [^ ]+##')
# The engine headers use offsetof on non-standard-layout types; those warnings are expected.
for src in bot_api bot_ext bot_map; do
  eval "$ENGINE_CXX -Wno-invalid-offsetof -I\"$RV\" -I\"$ROOT/src\" -c \"$ROOT/src/$src.cpp\" -o $src.o"
done

# Everything else only needs the public Redivivus server header.
FLAGS=(-std=c++17 -O1 -g -Wall -Wextra -I"$ROOT/src" -I"$ROOT/examples" -I"$ROOT/recorder" -I"$RV/Redivivus/Server/include")
for src in src/bot_actions.cpp src/bot_item_kind.cpp src/bot_levels.cpp src/bot_status.cpp examples/pathing.cpp examples/simple_bot.cpp examples/simple_bot_main.cpp \
           recorder/replay.cpp recorder/recorder.cpp; do
  "$CXX" "${FLAGS[@]}" -c "$ROOT/$src" -o "$(basename "${src%.cpp}").o"
done
API=(bot_api.o bot_ext.o bot_map.o bot_actions.o bot_item_kind.o bot_levels.o bot_status.o)
LINK=("$LIB" -lstdc++ -lm -lpthread -ldl)
"$CXX" simple_bot_main.o simple_bot.o pathing.o "${API[@]}" "${LINK[@]}" -o simple_bot
"$CXX" recorder.o replay.o simple_bot.o pathing.o "${API[@]}" "${LINK[@]}" -o recorder_bot

# Scenario bots (examples/scenarios/*.cpp, one program each, run with scripts/run_scenario.sh).
"$CXX" "${FLAGS[@]}" -c "$ROOT/examples/scenario.cpp" -o scenario.o
mkdir -p scenarios
for src in "$ROOT"/examples/scenarios/*.cpp; do
  name=$(basename "${src%.cpp}")
  "$CXX" "${FLAGS[@]}" -I"$ROOT/examples/scenarios" -c "$src" -o "scenarios/$name.o"
  "$CXX" "scenarios/$name.o" scenario.o "${API[@]}" "${LINK[@]}" -o "scenarios/$name"
done

# Campaign bots (examples/campaign, one program per class, run with scripts/run_campaign.sh): the same runtime with
# another build.
mkdir -p campaign
RUNTIME=()
for src in host campaign navigate fight town quests grid build plan; do
  "$CXX" "${FLAGS[@]}" -c "$ROOT/examples/campaign/$src.cpp" -o "campaign/$src.o"
  RUNTIME+=("campaign/$src.o")
done
for class in amazon sorceress necromancer paladin barbarian druid assassin; do
  "$CXX" "${FLAGS[@]}" -c "$ROOT/examples/campaign/$class.cpp" -o "campaign/build_$class.o"
  "$CXX" "${FLAGS[@]}" -DCAMPAIGN_BUILD="${class}Build" -c "$ROOT/examples/campaign/main.cpp" -o "campaign/main_$class.o"
  "$CXX" "campaign/main_$class.o" "campaign/build_$class.o" "${RUNTIME[@]}" "${API[@]}" "${LINK[@]}" -o "campaign/$class"
done
ls -la simple_bot recorder_bot scenarios/ campaign/
