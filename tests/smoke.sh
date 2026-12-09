#!/bin/bash
# End-to-end test. Needs a built tree (scripts/build.sh) and your own 1.14d files in D2_MPQ_DIR, so it
# runs locally, not in CI. Every case must exit 0.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
fails=0
run() {  # run <label> <env...> -- <class>
  local label=$1; shift
  env "$@" > /dev/null 2>&1; local rc=$?
  echo "$label exit=$rc"
  [ "$rc" -eq 0 ] || fails=$((fails + 1))
}
run "kill, Barbarian"         "$ROOT/scripts/run_example.sh" Barbarian 12345
run "kill, Paladin, x10"      SPEED=10 "$ROOT/scripts/run_example.sh" Paladin 777
run "drink a belt potion"     BOT_STAGE=P "$ROOT/scripts/run_example.sh" Amazon 12345
run "explore, record, check"  "$ROOT/scripts/run_recorder.sh" "$(mktemp --suffix=.json)" 12345
[ "$fails" -eq 0 ] && echo "smoke OK" || { echo "smoke FAILED ($fails)"; exit 1; }
