#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_campaign.sh [class] [seed]
#   Plays the whole of Normal difficulty with one class: Amazon, Sorceress, Necromancer, Paladin, Barbarian (default), Druid
#   or Assassin; seed: map seed of the first game (default 12345). docs/CAMPAIGN.md explains the log.
#   The character is kept in build/progress/<class>.d2s after every game: run the same command again to go on from there.
#   RESTART=1 starts over from saves/ (the old progress is kept as <class>.d2s.old). SPEED=4|7|10|max runs faster than real time.
#   BOT_HOURS=<n> stops after n hours, BOT_UNTIL=<quest> once that quest is done (den, andariel, duriel, mephisto, ...).
#   Exit code: 0 finished, 1 gave up, 2 configuration error, 3 BOT_HOURS is over.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
CLASS=${1:-Barbarian}
SEED=${2:-12345}
BOT=$ROOT/build/campaign/${CLASS,,}
PROGRESS=$ROOT/build/progress
[ -f "$ROOT/saves/$CLASS.d2s" ] || { echo "no save for class $CLASS in saves/" >&2; exit 2; }
[ -x "$BOT" ] || { echo "missing $BOT: run scripts/build.sh first" >&2; exit 2; }
[ -n "$(find "$D2_MPQ_DIR" -maxdepth 1 -iname d2data.mpq 2>/dev/null || true)" ] || { echo "no d2data.mpq in $D2_MPQ_DIR" >&2; exit 2; }
case "${SPEED:-}" in
  "") ;;
  4) export BOT_FPS=100 BOT_PUMP_MS=25 ;;
  7) export BOT_FPS=250 BOT_PUMP_MS=12 ;;
  10) export BOT_FPS=1000 BOT_PUMP_MS=25 ;;
  max) export BOT_FPS=2500 BOT_PUMP_MS=250 ;;
  *) echo "SPEED must be 4, 7, 10 or max" >&2; exit 2 ;;
esac
mkdir -p "$PROGRESS"
export D2_MPQ_DIR BOT_SEED=$SEED BOT_D2S=$ROOT/saves/$CLASS.d2s BOT_PROGRESS=$PROGRESS/$CLASS.d2s
if [ -n "${RESTART:-}" ] && [ -f "$BOT_PROGRESS" ]; then mv "$BOT_PROGRESS" "$BOT_PROGRESS.old"; fi
# The engine logs lines that start with a timestamp ("20..."); they are hidden here. The whole log stays beside the progress.
"$BOT" 2>&1 | tee "$PROGRESS/$CLASS.log" | grep --line-buffered -v "^20"
exit "${PIPESTATUS[0]}"
