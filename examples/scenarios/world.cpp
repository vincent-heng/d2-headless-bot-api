// Scenario "world": the reads about the game rather than the fight. Names and tables, levels and their maps (walked or not),
// warps, objects, quests and waypoints, the recipes and runewords of the game data, an NPC being talked to, and the
// character's own corpse after a death. In the Rogue Encampment and the Blood Moor. Packets: 0x13 0x41.
#include "common.h"

namespace {
enum { kDenOfEvil = 8 };

void expect(Scenario& s, const std::string& name, std::function<bool(Ctx&)> pred, int timeout = kTicksPerSecond * 3) {
    s.push_back(until(name, pred, timeout));
}
bool named(int ok, const char* got, const char* part) { return ok == 1 && strstr(got, part) != nullptr; }
}  // namespace

int main() {
    Scenario s;
    // Names and tables: no unit needed beyond the loaded game data.
    expect(s, "names from the game's own strings", [](Ctx&) {
        char m[64], l[64], u[64], t[64];
        int lo = 0, hi = 0;
        return named(bot_monster_name(kAkara, m, sizeof m), m, "Akara") && named(bot_level_name(kBloodMoor, l, sizeof l), l, "Blood") &&
               bot_super_unique_name(0, u, sizeof u) == 1 && u[0] && bot_string(3, t, sizeof t) >= 0 && bot_monster_hp_range(kFallen, &lo, &hi) == 1 &&
               lo > 0 && hi >= lo;
    });
    expect(s, "pure helpers: item kinds, acts and towns", [](Ctx&) {
        int tier = 0;
        return bot_item_kind("hp3", &tier) == BIK_HEALTH && tier == 3 && bot_level_act(kBloodMoor) == 1 && bot_level_act(40) == 2 &&
               bot_level_is_town(1) == 1 && bot_level_is_town(kBloodMoor) == 0;
    });
    expect(s, "Objects.txt facts: a waypoint class and a door class", [](Ctx&) {
        int doors = 0;
        for (int i = 0; i < BOT_OBJECT_CLASSES; i++) doors += bot_object_is_door(i) == 1;
        return bot_object_is_waypoint(119) == 1 && bot_object_is_waypoint(kObjStash) == 0 && doors > 0;
    });
    expect(s, "cube recipes and runewords of the data", [](Ctx&) {
        static BotCubeRecipe rc[512];
        static BotRuneword rw[256];
        const int nc = bot_cube_recipes(rc, 512), nr = bot_runeword_defs(rw, 256);
        const int unlockedWords = bot_unlock_server_runewords(), unlockedCubes = bot_unlock_ladder_recipes();
        printf("[scenario] %d cube recipes, %d runewords, unlocked %d runewords and %d recipes\n", nc, nr, unlockedWords, unlockedCubes);
        return nc > 0 && nr > 0 && unlockedWords > 0 && unlockedCubes > 0;
    });

    // The game and the character.
    expect(s, "game seed, difficulty, stats and resists", [](Ctx& c) {
        uint32_t lo = 0, hi = 0;
        const int ids[2] = {12, 7};  // level, maximum life (in 1/256)
        int v[2] = {}, res[4] = {-99, -99, -99, -99};
        return bot_game_seed(c.game, &lo, &hi) == 1 && bot_difficulty(c.game, c.name) == 0 && bot_self_stats(c.game, c.name, ids, 2, v) == 2 &&
               v[0] == c.me.level && (v[1] >> 8) == c.me.maxlife && bot_self_resists(c.game, c.name, res) == 1 && res[0] == 0 &&
               bot_skill_delayed(c.game, c.name) == 0;
    });
    expect(s, "a read of an unknown character says why", [](Ctx& c) {
        BotSelf me;
        return bot_self(c.game, "Nobody", &me) == 0 && bot_last_error() == BOT_NO_PLAYER && strcmp(bot_status_name(BOT_NO_PLAYER), "no player") == 0;
    });
    expect(s, "quests, waypoints and tombs of a new character", [](Ctx& c) {
        return bot_quest_state(c.game, c.name, 1, 0) == 0 && bot_waypoint_active(c.game, c.name, 0) == 1 &&
               bot_waypoint_active(c.game, c.name, 1) == 0 && bot_true_tomb(c.game, c.name) == 0 && bot_staff_tomb(c.game, c.name) == -1;
    });
    expect(s, "weapon type test: the start weapon swings but is not thrown", [](Ctx& c) {
        static BotItem is[64];
        const int n = bot_items(c.game, c.name, is, 64);
        for (int i = 0; i < n; i++)
            if (is[i].loc == BIL_EQUIPPED && is[i].bodyLoc == kBodyRightArm)
                return bot_item_skill_fit(c.game, c.name, is[i].id, 0) == 1 && bot_item_skill_fit(c.game, c.name, is[i].id, 2) == 0 &&
                       bot_skill_town(0) >= 0;
        return false;
    });
    expect(s, "a missile flies between two cells of the camp", [](Ctx& c) { return bot_shot_clear(c.game, c.name, c.me.x, c.me.y, c.me.x + 2, c.me.y) == 1; });

    // An NPC being talked to.
    s.push_back(teleportNear("teleport next to Akara", npcAt(kAkara, "akara"), 3));
    expect(s, "bot_monster_info: Akara is a town NPC", [](Ctx& c) {
        BotMonsterInfo i;
        return bot_monster_info(c.game, c.name, c.v["akara"], &i) == 1 && i.npc == 1 && i.classId == kAkara;
    });
    s.push_back(act("0x13 interact with Akara", [](Ctx& c) { bot_interact(BOT_UNIT_MONSTER, c.v["akara"]); }, 8));
    expect(s, "bot_interacted_npc names her", [](Ctx& c) { return bot_interacted_npc(c.game, c.name) == (long long)c.v["akara"]; });
    s.push_back(act("0x30 close the dialogue", [](Ctx& c) { bot_npc_close(c.v["akara"]); }, 8));

    // Objects made and removed by the test helpers.
    s.push_back(act("spawn a chest", [](Ctx& c) { c.v["chest"] = bot_spawn_object(c.game, c.name, BOT_OBJECT_CHEST, 3, 3); }, 6));
    s.push_back(act("remove it", [](Ctx& c) { bot_remove_object(c.game, c.name, c.v["chest"]); }, 8));
    expect(s, "the chest is gone", [](Ctx& c) {
        BotObjectInfo i;
        return c.v["chest"] != 0 && bot_object_info(c.game, c.name, c.v["chest"], &i) == 0;
    });

    // Levels, their maps and their warps.
    s.push_back(warpTo(kBloodMoor));
    expect(s, "the Blood Moor: its facts, rectangle, points and map", [](Ctx& c) {
        BotLevelInfo moor, plains;
        int x = 0, y = 0, w = 0, h = 0, px = 0, py = 0, wx[BOT_MAX_WARPS], wy[BOT_MAX_WARPS];
        if (bot_level_id(c.game, c.name) != kBloodMoor || bot_level_info(kBloodMoor, &moor) != 1 || bot_level_info(kColdPlains, &plains) != 1) return false;
        if (moor.waypoint != -1 || plains.waypoint < 0 || moor.monsterLevel <= 0) return false;
        if (bot_level_rect(c.game, c.name, kBloodMoor, &x, &y, &w, &h) != 1 || w <= 0 || h <= 0) return false;
        if (bot_level_point(c.game, c.name, kBloodMoor, BOT_POINT_CENTRE, &px, &py) != 1) return false;
        std::vector<uint8_t> map((size_t)w * h);
        if (bot_level_map(c.game, c.name, kBloodMoor, x, y, w, h, map.data()) != 1) return false;
        int free = 0;
        for (uint8_t v : map) free += v == 2;
        printf("[scenario] level %dx%d, %d free cells, %d warps\n", w, h, free, bot_level_warps(c.game, c.name, kBloodMoor, wx, wy, BOT_MAX_WARPS));
        return free > 1000 && bot_level_warps(c.game, c.name, kBloodMoor, wx, wy, BOT_MAX_WARPS) >= 0;
    });
    expect(s, "its exits include the Den of Evil, and the Cold Plains have a waypoint", [](Ctx& c) {
        BotLevelExit ex[16];
        BotPreset pr[256];
        const int n = bot_level_exits(c.game, c.name, kBloodMoor, ex, 16);
        int wx = 0, wy = 0;
        if (bot_level_presets(c.game, c.name, kBloodMoor, pr, 256) < 0) return false;
        if (bot_level_waypoint(c.game, c.name, kColdPlains, &wx, &wy) != 1) return false;
        for (int i = 0; i < n; i++)
            if (ex[i].toLevel == kDenOfEvil && ex[i].hasWarp) {
                c.v["wx"] = (uint32_t)ex[i].x;
                c.v["wy"] = (uint32_t)ex[i].y;
                return true;
            }
        return false;
    });
    s.push_back(teleportNear("teleport next to the Den of Evil entrance", [](Ctx& c, int* x, int* y) {
        *x = (int)c.v["wx"];
        *y = (int)c.v["wy"];
        return true;
    }, 8));
    expect(s, "the warp unit there leads to the Den of Evil", [](Ctx& c) {
        BotObject o[16];
        const int n = bot_warp_units(c.game, c.name, 60, o, 16);
        for (int i = 0; i < n; i++)
            if (bot_warp_dest(c.game, c.name, o[i].id) == kDenOfEvil) return true;
        return false;
    });
    s.push_back(act("print the levels and the state", [](Ctx& c) {
        bot_dump_levels(c.game, c.name);
        bot_dump_state(c.game, c.name);
    }, 2));

    // The character's own corpse.
    expect(s, "no corpse while alive", [](Ctx& c) {
        BotCorpse k;
        return bot_player_corpse(c.game, c.name, &k) == 0;
    });
    s.push_back({"die to a Fallen", [](Ctx& c) {
                     const int mode = bot_self_mode(c.game, c.name);
                     if (mode == 0 || mode == 17) return TASK_NEXT;
                     bot_set_vitals(c.game, c.name, 1, -1);
                     if (c.t % (kTicksPerSecond * 2) == 0) bot_spawn_monster(c.game, c.name, kFallen, 1, 0);
                     return c.t > kTicksPerSecond * 60 ? TASK_FAIL : TASK_RUN;
                 }});
    s.push_back(wait(kTicksPerSecond * 3));
    s.push_back({"0x41 respawn in town", [](Ctx& c) {
                     if (bot_level_id(c.game, c.name) == kTown) return TASK_NEXT;
                     if (c.t % kTicksPerSecond == 0) bot_respawn();
                     return c.t > kTicksPerSecond * 20 ? TASK_FAIL : TASK_RUN;
                 }});
    s.push_back(warpTo(kBloodMoor));
    expect(s, "bot_player_corpse finds the body left there", [](Ctx& c) {
        BotCorpse k;
        if (bot_player_corpse(c.game, c.name, &k) == 1) return true;
        if (c.t % (kTicksPerSecond * 2) == 0 && c.t) bot_teleport(c.game, c.name, c.me.x + 4, c.me.y);
        return false;
    }, kTicksPerSecond * 8);
    return scenario_main("world: names, tables, levels, maps, warps, quests, corpse", s);
}
