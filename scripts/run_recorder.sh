#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_recorder.sh [out.json] [seed] [class]
#   class: Amazon, Assassin, Barbarian (default), Druid, Necromancer, Paladin or Sorceress; BOT_REC_SCHEMATIC=1
#   writes a replay without names or map from your game files (the replay bank, scripts/record_bank.sh)
# Records the example bot (BOT_STAGE=B by default: explore Blood Moor and kill the first monster) into a
# replay (docs/REPLAY_FORMAT.md), then validates it. Monster and level names come from your own game
# files, through the engine. Open the result in viewer/replay_viewer.html.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
OUT=${1:-$ROOT/replay.json}
SEED=${2:-12345}
CLASS=${3:-Barbarian}
[ -f "$ROOT/saves/$CLASS.d2s" ] || { echo "no save for class $CLASS in saves/" >&2; exit 2; }
[ -x "$ROOT/build/recorder_bot" ] || { echo "missing build/recorder_bot: run scripts/build.sh first" >&2; exit 2; }
case "${SPEED:-}" in  # faster than real time; the replay's times are game seconds, so it is the same
  "") ;;
  4) export BOT_FPS=100 BOT_PUMP_MS=25 ;;
  7) export BOT_FPS=250 BOT_PUMP_MS=12 ;;
  10) export BOT_FPS=1000 BOT_PUMP_MS=25 ;;
  *) echo "SPEED must be 4, 7 or 10" >&2; exit 2 ;;
esac
export D2_MPQ_DIR BOT_PORT=${BOT_PORT:-4800} BOT_REC_TITLE="${BOT_REC_TITLE-, $CLASS}" BOT_SEED=$SEED BOT_STAGE=${BOT_STAGE:-B} BOT_REPLAY=$OUT BOT_D2S=$ROOT/saves/$CLASS.d2s
timeout "${RUN_TIMEOUT:-400}" "$ROOT/build/recorder_bot" 2>&1 | grep -v "^20" | tail -5
rc=${PIPESTATUS[0]}
[ "$rc" -eq 0 ] || { echo "recorder_bot exited with $rc" >&2; exit "$rc"; }
read -r -a check_args <<< "${CHECK_ARGS:-}"  # for example --loot 3 or --runs 2 --kills 10
python3 "$ROOT/recorder/check_replay.py" "$OUT" "${check_args[@]}"
