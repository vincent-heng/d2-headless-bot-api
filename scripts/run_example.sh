#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_example.sh [class] [seed]     (class: Amazon Paladin Barbarian Druid Assassin)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)}"
CLASS=${1:-Barbarian}
case "${SPEED:-}" in 4) export RD_FPS=100 RD_PUMP_MS=25;; 7) export RD_FPS=250 RD_PUMP_MS=12;; 10) export RD_FPS=1000 RD_PUMP_MS=25;; esac  # docs/SPEED.md
RD_SEED=${2:-12345} RD_STAGE=${RD_STAGE:-A} RD_D2S=$ROOT/saves/$CLASS.d2s timeout 300 "$ROOT/build/simple_bot" 2>&1 | grep -v "^20"
exit ${PIPESTATUS[0]}
