#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/record_bank.sh [--full] [class ...]
# Records the replay bank into replays/ (default classes: Barbarian Necromancer Sorceress), one run per
# class with a fixed seed, plus three demos when no class is given: LootDemo (items dropped and picked up),
# RunsDemo (two games, two seeds) and LootRun (kills, then picks up what the monsters drop).
# By default the replays are schematic: no monster, item or level names and no level map from your game
# files, only the path of the character, its life, experience, kills and pickups (docs/REPLAY_FORMAT.md);
# this is what is committed. With --full they carry the names and the real map read from your own game
# files, and go to replays/local/ (not committed; see replays/README.md). Each replay is validated; the
# committed ones must stay under 200 kB.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
FULL=0
if [[ "${1:-}" == "--full" ]]; then
  FULL=1
  shift
fi
CLASSES=("$@")
[ ${#CLASSES[@]} -gt 0 ] || CLASSES=(Barbarian Necromancer Sorceress)
MAX_BYTES=200000
if [ "$FULL" -eq 1 ]; then
  DIR=$ROOT/replays/local
  SCHEMATIC=0
else
  DIR=$ROOT/replays
  SCHEMATIC=1
fi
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
  if [ "$FULL" -eq 0 ] && [ "$size" -gt "$MAX_BYTES" ]; then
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
