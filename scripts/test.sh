#!/bin/bash
# Tests that need neither the engine nor game files (also run in CI): C++ unit tests of the actions,
# item kinds, path planning and replay writer, those of the pure parts of the campaign bots, then the Python tests of the replay checker.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CXX=${CXX:-clang++}
OUT=$ROOT/build/tests
mkdir -p "$OUT"
"$CXX" -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$ROOT/src" -I"$ROOT/examples" -I"$ROOT/recorder" \
  "$ROOT/tests/unit_tests.cpp" "$ROOT/src/bot_actions.cpp" "$ROOT/src/bot_item_kind.cpp" "$ROOT/src/bot_levels.cpp" "$ROOT/src/bot_status.cpp" "$ROOT/examples/pathing.cpp" \
  "$ROOT/recorder/replay.cpp" -o "$OUT/unit_tests"
"$OUT/unit_tests" "$OUT/sample_replay.json"
C=$ROOT/examples/campaign
"$CXX" -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$ROOT/src" -I"$ROOT/examples" "$ROOT/tests/campaign_tests.cpp" \
  "$C/grid.cpp" "$C/build.cpp" "$C/plan.cpp" "$C"/{amazon,sorceress,necromancer,paladin,barbarian,druid,assassin}.cpp \
  "$ROOT/src/bot_levels.cpp" -o "$OUT/campaign_tests"
# The campaign runtime itself, playing its first quest in a toy world (no engine).
"$CXX" -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$ROOT/src" -I"$ROOT/examples" "$ROOT/tests/campaign_sim.cpp" \
  "$C"/{campaign,navigate,fight,town,quests,grid,build,plan,necromancer,barbarian,paladin,assassin}.cpp \
  "$ROOT"/src/{bot_actions,bot_item_kind,bot_levels,bot_status}.cpp -o "$OUT/campaign_sim"
if ! "$OUT/campaign_sim" > "$OUT/campaign_sim.log"; then tail -n 30 "$OUT/campaign_sim.log"; exit 1; fi
grep '^====.*exit' "$OUT/campaign_sim.log"
"$OUT/campaign_tests"
# The C header must also compile as C.
echo '#include "bot_api.h"
int main(void) { BotSelf s; return bot_item_kind("hp1", 0) == BIK_HEALTH ? 0 * sizeof s : 1; }' > "$OUT/c_header.c"
"${CC:-clang}" -std=c99 -Wall -Wextra -Werror -pedantic -I"$ROOT/src" -c "$OUT/c_header.c" -o "$OUT/c_header.o"
REPLAY_FROM_UNIT_TESTS=$OUT/sample_replay.json python3 -m unittest discover -s "$ROOT/tests" -v 2>&1 | tail -n 4
