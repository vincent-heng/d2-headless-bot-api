// Level facts that need no engine access (see bot_api.h). The act of a level and the town levels follow the
// level ids of Levels.txt; docs/API_NOTES.md says what was checked against the engine.
#include "bot_api.h"

namespace {
// First level id of each act, and one past the last level id (Levels.txt has 137 rows, 0 is "None").
const int kActFirst[BOT_ACTS] = {1, 40, 75, 103, 109};
const int kLevelsEnd = 137;
}  // namespace

extern "C" int bot_level_act(int levelId) {
    if (levelId < kActFirst[0] || levelId >= kLevelsEnd) return -1;
    int act = 1;
    for (int i = 1; i < BOT_ACTS; i++)
        if (levelId >= kActFirst[i]) act = i + 1;
    return act;
}

extern "C" int bot_level_is_town(int levelId) {
    if (bot_level_act(levelId) < 0) return 0;
    for (int i = 0; i < BOT_ACTS; i++)
        if (levelId == kActFirst[i]) return 1;
    return 0;
}
