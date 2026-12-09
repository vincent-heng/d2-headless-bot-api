#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/record_bank.sh [--schematic] [class ...]
# Records the replay bank into replays/ (default classes: Barbarian Necromancer Sorceress), one run per
# class with a fixed seed, plus three demos when no class is given: LootDemo (items dropped and picked up),
# RunsDemo (two games, two seeds) and LootRun (kills, then picks up what the monsters drop).
# The replays carry the area, monster and item names and the map of the areas visited, read from your own
# game files through the engine (docs/REPLAY_FORMAT.md). With --schematic they carry none of it ("Area 1",
# "Item", a corridor along the path walked) and go to replays/schematic/, which is not committed.
# Each replay is validated and must stay under 400 kB.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
SCHEMATIC=0
if [[ "${1:-}" == "--schematic" ]]; then
  SCHEMATIC=1
  shift
fi
CLASSES=("$@")
[ ${#CLASSES[@]} -gt 0 ] || CLASSES=(Barbarian Necromancer Sorceress)
MAX_BYTES=400000
DIR=$ROOT/replays
[ "$SCHEMATIC" -eq 1 ] && DIR=$ROOT/replays/schematic
mkdir -p "$DIR"
fails=0
seed_of() {  # one fixed seed per class, so that the three replays do not show the same map
  case $1 in Barbarian) echo 12345 ;; Necromancer) echo 2026 ;; Sorceress) echo 777 ;; *) echo 12345 ;; esac
}
record() {  # record <name> <class> <seed> <title suffix> <check args> [VAR=value ...]
  local name=$1 class=$2 seed=$3 title=$4 check=$5 out size
  shift 5
  out=$DIR/$name.json
  if ! env "$@" BOT_REC_SCHEMATIC="$SCHEMATIC" BOT_REC_TITLE="$title" CHECK_ARGS="$check" BOT_PORT="${BOT_PORT:-4800}" \
    "$ROOT/scripts/run_recorder.sh" "$out" "$seed" "$class"; then
    echo "bank: $name FAILED"
    fails=$((fails + 1))
    return
  fi
  size=$(wc -c < "$out")
  if [ "$size" -gt "$MAX_BYTES" ]; then
    echo "bank: $name is over the $MAX_BYTES byte limit"
    fails=$((fails + 1))
  fi
}
for class in "${CLASSES[@]}"; do
  seed=$(seed_of "$class")
  record "$class" "$class" "$seed" ", $class" "" BOT_STAGE=B
done
if [ $# -eq 0 ]; then
  record LootDemo Sorceress 12345 ", Sorceress, loot demo" "--loot 5" BOT_STAGE=L
  record RunsDemo Barbarian 12345 ", Barbarian, two runs" "--runs 2 --kills 10" BOT_STAGE=R SPEED=10 RUN_TIMEOUT=900 BOT_SEEDS=12345,777
  record LootRun Barbarian 12345 ", Barbarian, loot run" "--loot 2 --gold 1" BOT_STAGE=K SPEED=10 RUN_TIMEOUT=900
fi
if [ "$fails" -ne 0 ]; then
  echo "bank FAILED ($fails)"
  exit 1
fi
echo "bank OK"
