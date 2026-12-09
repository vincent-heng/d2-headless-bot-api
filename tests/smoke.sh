#!/bin/bash
# End-to-end smoke test (needs your own 1.14d files and a built tree): the example bot must kill a monster, exit code 0.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
for c in Barbarian Paladin; do
  "$ROOT/scripts/run_example.sh" $c 12345 > /dev/null; rc=$?
  echo "$c exit=$rc"; [ $rc -eq 0 ] || exit 1
done
