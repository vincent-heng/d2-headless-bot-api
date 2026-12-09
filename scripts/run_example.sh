#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_example.sh [class] [seed]
#   class: Amazon, Sorceress, Necromancer, Paladin, Barbarian (default), Druid or Assassin; seed: map seed (default 12345)
#   BOT_STAGE=A|B|P|M|L|R selects the task (see examples/simple_bot.cpp); SPEED=4|7|10 runs faster than real
#   time (docs/SPEED.md). Exit code 0 = the task succeeded.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
CLASS=${1:-Barbarian}
SEED=${2:-12345}
[ -x "$ROOT/build/simple_bot" ] || { echo "missing build/simple_bot: run scripts/build.sh first" >&2; exit 2; }
[ -f "$ROOT/saves/$CLASS.d2s" ] || { echo "no save for class $CLASS in saves/" >&2; exit 2; }
case "${SPEED:-}" in
  "") ;;
  4) export BOT_FPS=100 BOT_PUMP_MS=25 ;;
  7) export BOT_FPS=250 BOT_PUMP_MS=12 ;;
  10) export BOT_FPS=1000 BOT_PUMP_MS=25 ;;
  *) echo "SPEED must be 4, 7 or 10" >&2; exit 2 ;;
esac
export D2_MPQ_DIR BOT_SEED=$SEED BOT_STAGE=${BOT_STAGE:-A} BOT_D2S=$ROOT/saves/$CLASS.d2s
# The engine logs lines that start with a timestamp ("20..."); they are hidden here.
timeout "${RUN_TIMEOUT:-300}" "$ROOT/build/simple_bot" 2>&1 | grep -v "^20"
exit "${PIPESTATUS[0]}"
