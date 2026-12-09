#!/bin/bash
# End-to-end test. Needs a built tree (scripts/build.sh) and your own 1.14d files in D2_MPQ_DIR, so it
# runs locally, not in CI. Every case must exit 0.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
REPLAY=$(mktemp --suffix=.json) || exit 1
trap 'rm -f "$REPLAY"' EXIT
fails=0
run() {  # run <label> [VAR=value ...] <command> [args ...]
  local label=$1 rc
  shift
  env "$@" > /dev/null 2>&1
  rc=$?
  echo "$label exit=$rc"
  [ "$rc" -eq 0 ] || fails=$((fails + 1))
}
run "kill, Barbarian"         "$ROOT/scripts/run_example.sh" Barbarian 12345
run "kill, Paladin, x10"      SPEED=10 "$ROOT/scripts/run_example.sh" Paladin 777
run "drink a belt potion"     BOT_STAGE=P "$ROOT/scripts/run_example.sh" Amazon 12345
run "kill, Sorceress"         "$ROOT/scripts/run_example.sh" Sorceress 12345
run "kill, Necromancer, x4"   SPEED=4 "$ROOT/scripts/run_example.sh" Necromancer 2026
run "world calls, Sorceress"   BOT_STAGE=M "$ROOT/scripts/run_example.sh" Sorceress 12345
run "loot, pick up, Sorceress" BOT_STAGE=L "$ROOT/scripts/run_example.sh" Sorceress 12345
run "loot, record, check"     BOT_STAGE=L CHECK_ARGS="--loot 5" "$ROOT/scripts/run_recorder.sh" "$REPLAY" 12345 Sorceress
run "runs, 2 games x 10 kills"  BOT_STAGE=R BOT_SEEDS=12345,777 SPEED=10 RUN_TIMEOUT=900 "$ROOT/scripts/run_example.sh" Barbarian 12345
run "runs, record, check"     BOT_STAGE=R SPEED=10 RUN_TIMEOUT=900 CHECK_ARGS="--runs 2 --kills 10" BOT_SEEDS=12345,777 "$ROOT/scripts/run_recorder.sh" "$REPLAY" 12345
run "loot run, 2 items + gold"  BOT_STAGE=K SPEED=10 RUN_TIMEOUT=900 "$ROOT/scripts/run_example.sh" Barbarian 12345
run "loot run, record, check" BOT_STAGE=K SPEED=10 RUN_TIMEOUT=900 CHECK_ARGS="--loot 2 --gold 1" "$ROOT/scripts/run_recorder.sh" "$REPLAY" 12345
run "explore, record, check"  "$ROOT/scripts/run_recorder.sh" "$REPLAY" 12345
if [ "$fails" -ne 0 ]; then
  echo "smoke FAILED ($fails)"
  exit 1
fi
echo "smoke OK"
