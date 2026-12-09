#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/record_bank.sh [class ...]
# Records the replay bank into replays/<class>.json (default: Barbarian Necromancer Sorceress), one run per
# class with a fixed seed, in schematic mode: no monster or level names and no level map from your game
# files, only the path of the character, its life, experience and kills (docs/REPLAY_FORMAT.md). Each
# replay is validated and must stay under 200 kB.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
CLASSES=("$@")
[ ${#CLASSES[@]} -gt 0 ] || CLASSES=(Barbarian Necromancer Sorceress)
MAX_BYTES=200000
mkdir -p "$ROOT/replays"
fails=0
seed_of() {  # one fixed seed per class, so that the three replays do not show the same map
  case $1 in Barbarian) echo 12345 ;; Necromancer) echo 2026 ;; Sorceress) echo 777 ;; *) echo 12345 ;; esac
}
for class in "${CLASSES[@]}"; do
  out=$ROOT/replays/$class.json
  seed=$(seed_of "$class")
  if ! BOT_REC_SCHEMATIC=1 BOT_PORT=${BOT_PORT:-4800} "$ROOT/scripts/run_recorder.sh" "$out" "$seed" "$class"; then
    echo "bank: $class FAILED"
    fails=$((fails + 1))
    continue
  fi
  size=$(wc -c < "$out")
  if [ "$size" -gt "$MAX_BYTES" ]; then
    echo "bank: $class is $size bytes, over the $MAX_BYTES limit"
    fails=$((fails + 1))
  fi
done
if [ $# -eq 0 ]; then  # the loot demo: the bot drops items of every quality and picks them up (BOT_STAGE=L)
  if ! BOT_STAGE=L BOT_REC_SCHEMATIC=1 BOT_REC_TITLE=", Sorceress, loot demo" CHECK_ARGS="--loot 5" BOT_PORT=${BOT_PORT:-4800}     "$ROOT/scripts/run_recorder.sh" "$ROOT/replays/LootDemo.json" 12345 Sorceress; then
    echo "bank: LootDemo FAILED"
    fails=$((fails + 1))
  fi
fi
if [ $# -eq 0 ]; then  # the runs demo: 10 kills, leave, join a new game with the same character, 10 kills (BOT_STAGE=R)
  if ! BOT_STAGE=R SPEED=10 RUN_TIMEOUT=900 BOT_REC_SCHEMATIC=1 BOT_REC_TITLE=", Barbarian, two runs" CHECK_ARGS="--runs 2 --kills 10" BOT_PORT=${BOT_PORT:-4800}     "$ROOT/scripts/run_recorder.sh" "$ROOT/replays/RunsDemo.json" 12345 Barbarian; then
    echo "bank: RunsDemo FAILED"
    fails=$((fails + 1))
  fi
fi
if [ "$fails" -ne 0 ]; then
  echo "bank FAILED ($fails)"
  exit 1
fi
echo "bank OK"
