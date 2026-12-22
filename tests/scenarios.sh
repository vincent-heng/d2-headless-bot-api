#!/bin/bash
# Runs every scenario bot (needs scripts/build.sh and D2_MPQ_DIR, the user's own 1.14d game files), then checks with
# tests/packet_coverage.py that the runs together sent every opcode the API wraps.
# usage: D2_MPQ_DIR=... tests/scenarios.sh [scenario ...]   (default: all); CLASS, SEED and SPEED as run_scenario.sh.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
LOG=$ROOT/build/scenarios/sent.log
mkdir -p "$ROOT/build/scenarios"
: > "$LOG"
export SCENARIO_SENT_LOG=$LOG
NAMES=("$@")
if [ ${#NAMES[@]} -eq 0 ]; then
  NAMES=("$ROOT"/examples/scenarios/*.cpp)
  NAMES=("${NAMES[@]##*/}")
  NAMES=("${NAMES[@]%.cpp}")
fi
FAILED=()
PORT=${BOT_PORT:-4123}
for n in "${NAMES[@]}"; do
  echo "=== scenario $n"
  BOT_PORT=$PORT "$ROOT/scripts/run_scenario.sh" "$n" "${CLASS:-Barbarian}" "${SEED:-12345}" > "$ROOT/build/scenarios/$n.log" 2>&1
  rc=$?
  grep -E "^\[(check|scenario)\]" "$ROOT/build/scenarios/$n.log"
  [ "$rc" -eq 0 ] || FAILED+=("$n")
  PORT=$((PORT + 1))   # a fresh port: the previous server's socket may still be in TIME_WAIT
done
echo "=== failed scenarios: ${FAILED[*]:-none}"
if [ $# -eq 0 ]; then python3 "$ROOT/tests/packet_coverage.py" --sent "$LOG" || FAILED+=("coverage"); fi
[ ${#FAILED[@]} -eq 0 ]
