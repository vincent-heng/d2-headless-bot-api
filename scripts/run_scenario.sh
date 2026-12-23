#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_scenario.sh <scenario> [class] [seed]
#   scenario: a program of build/scenarios (movement, skills, npc_dialog, trade, merc, inventory, belt, cube_stash,
#   waypoint_respawn, social); class: Amazon, Sorceress, Necromancer, Paladin, Barbarian (default), Druid or Assassin;
#   seed: map seed (default 12345). SPEED=4|7|10 runs faster than real time (docs/SPEED.md). BOT_D2S=<save> runs
#   another character instead (the skill and stat point packets need a character with unspent points).
#   Exit code 0 = every task ran and every hard check passed (docs/PACKETS.md).
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
NAME=${1:?usage: scripts/run_scenario.sh <scenario> [class] [seed]}
CLASS=${2:-Barbarian}
SEED=${3:-12345}
BIN=$ROOT/build/scenarios/$NAME
if [ ! -x "$BIN" ]; then
  names=("$ROOT"/examples/scenarios/*.cpp)
  names=("${names[@]##*/}")
  echo "missing $BIN: run scripts/build.sh first (scenarios: ${names[*]%.cpp})" >&2
  exit 2
fi
BOT_D2S=${BOT_D2S:-$ROOT/saves/$CLASS.d2s}
[ -f "$BOT_D2S" ] || { echo "no save $BOT_D2S (class $CLASS)" >&2; exit 2; }
case "${SPEED:-}" in
  "") ;;
  4) export BOT_FPS=100 BOT_PUMP_MS=25 ;;
  7) export BOT_FPS=250 BOT_PUMP_MS=12 ;;
  10) export BOT_FPS=1000 BOT_PUMP_MS=25 ;;
  *) echo "SPEED must be 4, 7 or 10" >&2; exit 2 ;;
esac
export D2_MPQ_DIR BOT_SEED=$SEED BOT_D2S
# The engine logs lines that start with a timestamp ("20..."); they are hidden here.
timeout "${RUN_TIMEOUT:-600}" "$BIN" 2>&1 | grep -v "^20"
exit "${PIPESTATUS[0]}"
