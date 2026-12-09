#!/bin/bash
# usage: D2_MPQ_DIR=<your 1.14d folder> scripts/run_recorder.sh [out.json] [seed]
# Writes a replay (docs/REPLAY_FORMAT.md) and validates it. replay_names.tsv is generated from your own game files.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${D2_MPQ_DIR:?set D2_MPQ_DIR to your own Diablo II 1.14d folder}"
OUT=${1:-$ROOT/replay.json}; SEED=${2:-12345}
[ -f "$ROOT/replay_names.tsv" ] || python3 "$ROOT/recorder/recorder.py" names "$ROOT/replay_names.tsv"
RD_PORT=${RD_PORT:-4800} RD_SEED=$SEED RD_STAGE=${RD_STAGE:-B} RD_NAMES=$ROOT/replay_names.tsv RD_REPLAY=$OUT RD_D2S=$ROOT/saves/Barbarian.d2s timeout 400 "$ROOT/build/recorder_bot" 2>&1 | grep -v "^20" | tail -5
python3 "$ROOT/recorder/recorder.py" check "$OUT"
