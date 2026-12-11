// Unit tests of the parts that need no engine: packet building, item kinds, path planning and the
// replay writer. Run: scripts/test.sh. With a path argument, also writes a sample replay there (the
// Python test then validates it with recorder/check_replay.py).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "bot_api.h"
#include "pathing.h"
#include "replay.h"

static int g_failures = 0, g_checks = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        g_checks++;                                                              \
        if (!(cond)) {                                                           \
            g_failures++;                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

static std::vector<uint8_t> g_sent;
static void capture(const uint8_t* data, size_t size) { g_sent.assign(data, data + size); }

static void testActions() {
    bot_set_sender(nullptr);
    CHECK(bot_move_to(1, 2) == 0);  // no sender installed
    bot_set_sender(capture);
    CHECK(bot_move_to(0x1234, 0x5678) == 1);
    CHECK((g_sent == std::vector<uint8_t>{0x03, 0x34, 0x12, 0x78, 0x56}));
    CHECK(bot_attack_unit(0xAABBCCDD) == 1);
    CHECK((g_sent == std::vector<uint8_t>{0x06, 1, 0, 0, 0, 0xDD, 0xCC, 0xBB, 0xAA}));
    CHECK(bot_use_potion(7) == 1);
    CHECK(g_sent.size() == 13 && g_sent[0] == 0x26 && g_sent[1] == 7 && g_sent[5] == 0 && g_sent[12] == 0);
    CHECK(bot_pickup_item(0x01020304) == 1);
    CHECK((g_sent == std::vector<uint8_t>{0x16, 4, 0, 0, 0, 0x04, 0x03, 0x02, 0x01, 0, 0, 0, 0}));
    bot_set_sender(nullptr);
    CHECK(bot_pickup_item(1) == 0);
}

static void testLevels() {
    // Level ids of the acts: 1..39 (town: Rogue Encampment), 40..74 (Lut Gholein), 75..102 (Kurast Docks),
    // 103..108 (Pandemonium Fortress), 109..136 (Harrogath).
    const int first[5] = {1, 40, 75, 103, 109}, last[5] = {39, 74, 102, 108, 136};
    for (int a = 0; a < 5; a++) {
        CHECK(bot_level_act(first[a]) == a + 1);
        CHECK(bot_level_act(last[a]) == a + 1);
        CHECK(bot_level_is_town(first[a]) == 1);
        CHECK(bot_level_is_town(first[a] + 1) == 0);
    }
    CHECK(bot_level_act(0) == -1);  // "None"
    CHECK(bot_level_act(-5) == -1);
    CHECK(bot_level_act(137) == -1);
    CHECK(bot_level_is_town(0) == 0 && bot_level_is_town(137) == 0 && bot_level_is_town(-1) == 0);
    CHECK(bot_level_is_town(2) == 0);  // Blood Moor
}

static void testStatusNames() {
    CHECK(std::strcmp(bot_status_name(BOT_OK), "ok") == 0);
    CHECK(std::strcmp(bot_status_name(BOT_NO_GAME), "no game") == 0);
    CHECK(std::strcmp(bot_status_name(BOT_GAME_BUSY), "game busy") == 0);
    CHECK(std::strcmp(bot_status_name(BOT_NO_PLAYER), "no player") == 0);
    CHECK(std::strcmp(bot_status_name(BOT_NO_DATA), "no data") == 0);
    CHECK(std::strcmp(bot_status_name((BotStatus)99), "?") == 0);
}

static void testItemKinds() {
    int tier = -1;
    CHECK(bot_item_kind("hp1", &tier) == BIK_HEALTH && tier == 1);
    CHECK(bot_item_kind("mp5", &tier) == BIK_MANA && tier == 5);
    CHECK(bot_item_kind("rvl", &tier) == BIK_REJUV && tier == 2);
    CHECK(bot_item_kind("tsc", &tier) == BIK_TP_SCROLL && tier == 0);
    CHECK(bot_item_kind("ibk", nullptr) == BIK_ID_TOME);
    CHECK(bot_item_kind("vbl", nullptr) == BIK_BELT);
    CHECK(bot_item_kind("hp6", &tier) == BIK_OTHER && tier == 0);
    CHECK(bot_item_kind("hp1x", nullptr) == BIK_OTHER);
    CHECK(bot_item_kind("hax", nullptr) == BIK_OTHER);
    CHECK(bot_item_kind("", nullptr) == BIK_OTHER);
    CHECK(bot_item_kind(nullptr, &tier) == BIK_OTHER && tier == 0);
}

static void testPathing() {
    const int n = 41;
    std::vector<uint8_t> g((size_t)n * n, 2);
    int wx = 0, wy = 0;
    // Open field: the waypoint lies on the way to the goal, `lookahead` steps away.
    CHECK(path_next_waypoint(g.data(), n, 40, 20, 5, &wx, &wy));
    CHECK(wx == 25 && wy >= 15 && wy <= 25);  // shortest 8-way paths advance one column per step
    // A wall at x = 25 with a gap at the bottom: the path must go around through the gap.
    for (int y = 0; y < n - 6; y++) g[(size_t)y * n + 25] = 1;
    CHECK(path_next_waypoint(g.data(), n, 35, 20, 200, &wx, &wy));
    CHECK(wx > 25);  // reached the far side
    CHECK(path_next_waypoint(g.data(), n, 35, 20, 8, &wx, &wy));
    CHECK(wx <= 25 && wy > 20);  // early waypoints head down towards the gap
    // Enclosed start: nothing reachable.
    std::vector<uint8_t> boxed((size_t)n * n, 1);
    CHECK(!path_next_waypoint(boxed.data(), n, 0, 0, 5, &wx, &wy));
    CHECK(!path_next_waypoint(nullptr, n, 0, 0, 5, &wx, &wy));
}

static void testJsonEscape() {
    CHECK(jsonEscape("Blood Moor") == "Blood Moor");
    CHECK(jsonEscape("a\"b\\c") == "a\\\"b\\\\c");
    CHECK(jsonEscape("tab\tnl\n") == "tab\\tnl\\n");
    CHECK(jsonEscape(std::string("\x01", 1)) == "\\u0001");
    CHECK(jsonEscape("\xC3\xA9t\xC3\xA9") == "\xC3\xA9t\xC3\xA9");  // valid UTF-8 kept
    CHECK(jsonEscape("caf\xE9") == "caf\xEF\xBF\xBD");             // latin-1 byte replaced
    CHECK(jsonEscape("\xC0\xAF") == "\xEF\xBF\xBD\xEF\xBF\xBD");    // overlong encoding rejected
}

static Replay sampleReplay() {
    Replay r;
    std::vector<uint8_t> cells(20 * 10, 2);
    for (int i = 0; i < 20; i++) cells[i] = 1;  // top row blocked
    r.addCollision(2, -100, 50, 20, 10, cells.data());
    r.setLevelName(2, "Blood \"Moor\"");
    r.setArrival(2, -95, 55);
    r.setArrival(2, 0, 0);  // ignored: only the first arrival counts
    r.setWarps(2, {{-82, 58}});
    for (int i = 0; i < 6; i++) {
        ReplayFrame f = {0.5 * i, 2, -95 + i, 55, 55, 55, 10, 10, i < 4 ? 0 : 18, 1, {}};
        if (i < 3) f.mon.push_back({9, "Fallen", -90, 55, 3 - i, 3});
        r.addFrame(f);
    }
    ReplayEvent area;
    area.t = 0;
    area.levelId = 2;
    area.kind = "area";
    area.name = "Blood \"Moor\"";
    r.addEvent(area);
    ReplayEvent kill;
    kill.t = 1.2;
    kill.levelId = 2;
    kill.kind = "kill";
    kill.type = "Fallen";
    kill.x = -90;
    kill.y = 55;
    r.addEvent(kill);
    return r;
}

static void testReplay(const char* outPath) {
    Replay r = sampleReplay();
    r.attributeKillXp();
    CHECK(r.events()[1].xp == 18);  // the gain at t = 2.0 goes to the kill at t = 1.2
    const std::string json = r.toJson("Test \"run\"", 25);
    CHECK(json.find("\"title\":\"Test \\\"run\\\"\"") != std::string::npos);
    CHECK(json.find("\"area\":\"Blood \\\"Moor\\\"\"") != std::string::npos);
    CHECK(json.find("\"origin\":[-100,50],\"w\":20,\"h\":10") != std::string::npos);
    CHECK(json.find("\"label\":\"Spawn\"") != std::string::npos);
    CHECK(json.find("\"label\":\"Warp 0\"") != std::string::npos);
    CHECK(json.find("\"xp\":18") != std::string::npos);
    CHECK(json.find("\"x\":5,\"y\":5") != std::string::npos);  // first frame relative to the origin
    {  // streaming: resetTimeline keeps the map, clear drops it
        Replay seg = sampleReplay();
        seg.resetTimeline();
        CHECK(seg.frames().empty() && seg.events().empty());
        seg.addFrame({3.0, 2, -95, 55, 1, 1, 1, 1, 0, 1, {}});
        CHECK(seg.toJson("seg", 25).find("\"origin\":[-100,50],\"w\":20,\"h\":10") != std::string::npos);
        seg.clear();
        CHECK(seg.frames().empty() && seg.toJson("empty", 25).find("\"origin\"") == std::string::npos);
    }
    // Schematic mode: nothing from the level data (no cell of the collision map, no warp), only a corridor along
    // the path.
    {
        Replay s = sampleReplay();
        const std::string sj = s.toJson("Schematic", 25, true);
        CHECK(sj.find("\"label\":\"Warp") == std::string::npos);
        CHECK(sj.find("\"label\":\"Spawn\"") != std::string::npos);
        // Frames walk from x = -95 to -90 at y = 55: the box is the path plus 4 cells on every side.
        CHECK(sj.find("\"origin\":[-99,51],\"w\":14,\"h\":9") != std::string::npos);
        CHECK(sj.find("\"rows\":[\n\"11111111111111\",") != std::string::npos);  // the top margin is blocked
        CHECK(sj.find("\"x\":4,\"y\":4") != std::string::npos);                    // first frame, relative to the box
        Replay same;
        same.addFrame({0, 2, 10, 10, 1, 1, 1, 1, 0, 1, {}});
        same.addFrame({0.5, 2, 10, 10, 1, 1, 1, 1, 0, 1, {}});  // same cell twice: no division by zero
        CHECK(same.toJson("same", 25, true).find("\"w\":9,\"h\":9") != std::string::npos);
    }
    {  // loot and leave events
        Replay l = sampleReplay();
        ReplayEvent leave;
        leave.t = 1.0;
        leave.levelId = 2;
        leave.kind = "leave";
        leave.name = "Area 2";
        l.addEvent(leave);
        ReplayEvent loot;
        loot.t = 1.5;
        loot.levelId = 2;
        loot.kind = "loot";
        loot.item = "Item";
        loot.quality = 7;
        l.addEvent(loot);
        const std::string lj = l.toJson("Loot", 25);
        CHECK(lj.find("\"k\":\"leave\",\"name\":\"Area 2\"") != std::string::npos);
        CHECK(lj.find("\"k\":\"loot\",\"item\":\"Item\",\"q\":7") != std::string::npos);
        ReplayEvent gold = leave;
        gold.kind = "gold";
        gold.amount = 37;
        l.addEvent(gold);
        CHECK(l.toJson("Gold", 25).find("\"k\":\"gold\",\"amount\":37") != std::string::npos);
        ReplayEvent exitGame = leave, joinGame = leave;
        exitGame.kind = "exit";
        exitGame.name = "Left game 1 of 2, 10 kills";
        joinGame.kind = "join";
        joinGame.name = "Joined game 2 of 2";
        l.addEvent(exitGame);
        l.addEvent(joinGame);
        const std::string gj = l.toJson("Runs", 25);
        CHECK(gj.find("\"k\":\"exit\",\"name\":\"Left game 1 of 2, 10 kills\"") != std::string::npos);
        CHECK(gj.find("\"k\":\"join\",\"name\":\"Joined game 2 of 2\"") != std::string::npos);
    }
    Replay empty;
    CHECK(empty.toJson("t", 25).find("\"areas\":[\n]") != std::string::npos);
    if (outPath) {
        FILE* f = fopen(outPath, "wb");
        CHECK(f != nullptr);
        if (f) {
            fwrite(json.data(), 1, json.size(), f);
            fclose(f);
        }
    }
}

int main(int argc, char** argv) {
    testActions();
    testStatusNames();
    testItemKinds();
    testLevels();
    testPathing();
    testJsonEscape();
    testReplay(argc > 1 ? argv[1] : nullptr);
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
