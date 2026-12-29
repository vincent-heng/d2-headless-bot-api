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

// Size of each client packet in the network layer's framing table (D2Net/Src/Server.cpp, client to server,
// pinned engine); 0 = variable (0x14, 0x15) or never sent. A wrapper that sends another size would break the stream.
static const int kFrameSize[0x71] = {
    0, 5, 9, 5, 9, 5, 9, 9, 5, 9, 9, 1, 5, 9, 9, 5,            // 0x00
    9, 9, 1, 9, 0, 0, 13, 5, 17, 5, 9, 9, 3, 9, 9, 17,        // 0x10
    13, 9, 5, 9, 5, 9, 13, 9, 9, 9, 9, 0, 0, 1, 3, 9,         // 0x20
    9, 9, 17, 17, 5, 17, 9, 5, 13, 5, 3, 3, 9, 5, 5, 3,       // 0x30
    1, 1, 1, 1, 17, 9, 13, 13, 1, 9, 0, 9, 5, 3, 0, 7,        // 0x40
    9, 9, 5, 1, 1, 0, 0, 0, 3, 17, 0, 0, 0, 7, 6, 5,          // 0x50
    1, 3, 5, 5, 0, 0, 0, 46, 37, 1, 1, 1, 0, 13, 1, 0,        // 0x60
    1};

// Sends with the capture sender and compares the bytes, then checks the size against the framing table.
static bool sent(int ret, std::vector<uint8_t> want) {
    if (ret != 1 || g_sent != want) return false;
    const int op = want[0];
    return op <= 0x70 && (kFrameSize[op] == 0 || kFrameSize[op] == (int)want.size());
}
static std::vector<uint8_t> unitBytes(uint8_t op, uint8_t type) { return {op, type, 0, 0, 0, 0x44, 0x33, 0x22, 0x11}; }
static std::vector<uint8_t> xyBytes(uint8_t op) { return {op, 0x34, 0x12, 0x78, 0x56}; }

// Every wrapper: exact bytes (layouts in docs/API_NOTES.md, verified against PlayerMsg.cpp) and its range checks.
static void testAllPackets() {
    bot_set_sender(capture);
    const uint32_t G = 0x11223344;
    // Joining and leaving.
    CHECK(bot_game_logon(0xA1B2C3D4, 0x0102, 4, "Bot") == 1);
    {
        std::vector<uint8_t> w(37, 0);
        w[0] = 0x68; w[1] = 0xD4; w[2] = 0xC3; w[3] = 0xB2; w[4] = 0xA1; w[5] = 0x02; w[6] = 0x01; w[7] = 4; w[8] = 0x0e;
        w[0x15] = 'B'; w[0x16] = 'o'; w[0x17] = 't';
        CHECK(sent(1, w));
    }
    CHECK(bot_game_logon(1, 1, 0, "A") == 0 && bot_game_logon(1, 1, 0, "SixteenCharsName") == 0 && bot_game_logon(1, 1, 0, nullptr) == 0);
    CHECK(sent(bot_enter_game(), {0x6B}));
    CHECK(sent(bot_leave_game(), {0x69}));
    // Movement.
    CHECK(sent(bot_walk_to(0x1234, 0x5678), xyBytes(0x01)));
    CHECK(sent(bot_walk_to_unit(BOT_UNIT_MONSTER, G), unitBytes(0x02, 1)));
    CHECK(sent(bot_move_to(0x1234, 0x5678), xyBytes(0x03)));
    CHECK(sent(bot_run_to_unit(BOT_UNIT_OBJECT, G), unitBytes(0x04, 2)));
    CHECK(bot_run_to_unit(6, G) == 0 && bot_run_to_unit(-1, G) == 0);
    CHECK(sent(bot_start_running(), {0x53}));
    CHECK(sent(bot_stop_running(), {0x54}));
    CHECK(sent(bot_sync_position(0x1234, 0x5678), xyBytes(0x5F)));
    CHECK(sent(bot_keepalive(), {0x0B}));
    // Skills.
    CHECK(sent(bot_select_skill(0x24, 1, BOT_SKILL_OWNER_SELF), {0x3C, 0x24, 0, 0, 0x80, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK(sent(bot_select_skill(0x24, 0, G), {0x3C, 0x24, 0, 0, 0, 0x44, 0x33, 0x22, 0x11}));
    CHECK(bot_select_skill(-1, 0, 0) == 0);
    CHECK(sent(bot_left_skill_at(0x1234, 0x5678), xyBytes(0x05)));
    CHECK(sent(bot_left_skill_on_unit(BOT_UNIT_MONSTER, G), unitBytes(0x06, 1)));
    CHECK(sent(bot_left_skill_on_unit_hold(BOT_UNIT_MONSTER, G), unitBytes(0x07, 1)));
    CHECK(sent(bot_left_skill_at_repeat(0x1234, 0x5678), xyBytes(0x08)));
    CHECK(sent(bot_left_skill_on_unit_repeat(BOT_UNIT_MONSTER, G), unitBytes(0x09, 1)));
    CHECK(sent(bot_left_skill_on_unit_hold_repeat(BOT_UNIT_PLAYER, G), unitBytes(0x0A, 0)));
    CHECK(sent(bot_right_skill_at(0x1234, 0x5678), xyBytes(0x0C)));
    CHECK(sent(bot_right_skill_on_unit(BOT_UNIT_MONSTER, G), unitBytes(0x0D, 1)));
    CHECK(sent(bot_right_skill_on_unit_hold(BOT_UNIT_MONSTER, G), unitBytes(0x0E, 1)));
    CHECK(sent(bot_right_skill_at_repeat(0x1234, 0x5678), xyBytes(0x0F)));
    CHECK(sent(bot_right_skill_on_unit_repeat(BOT_UNIT_MONSTER, G), unitBytes(0x10, 1)));
    CHECK(sent(bot_right_skill_on_unit_hold_repeat(BOT_UNIT_ITEM, G), unitBytes(0x11, 4)));
    CHECK(sent(bot_stop_channel_skill(), {0x12}));
    CHECK(sent(bot_skill_point(0x105), {0x3B, 0x05, 0x01}));
    CHECK(bot_skill_point(-1) == 0 && bot_skill_point(0x10000) == 0);
    CHECK(sent(bot_stat_points(3, 1), {0x3A, 3, 0}));
    CHECK(sent(bot_stat_points(0, 100), {0x3A, 0, 99}));
    CHECK(bot_stat_points(16, 1) == 0 && bot_stat_points(0, 0) == 0 && bot_stat_points(0, 101) == 0);
    CHECK(sent(bot_set_hotkey(3, 0x24, 1, BOT_SKILL_OWNER_SELF), {0x51, 0x24, 0x80, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK(sent(bot_set_hotkey(15, -1, 0, BOT_SKILL_OWNER_SELF), {0x51, 0xFF, 0x7F, 15, 0, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK(bot_set_hotkey(16, 1, 0, 0) == 0 && bot_set_hotkey(0, 0x7FFF, 0, 0) == 0 && bot_set_hotkey(0, -2, 0, 0) == 0);
    // Units, objects and NPCs.
    CHECK(sent(bot_interact(BOT_UNIT_OBJECT, G), unitBytes(0x13, 2)));
    CHECK(sent(bot_interact(BOT_UNIT_WARP, G), unitBytes(0x13, 5)));
    CHECK(sent(bot_activate_object(G), {0x3D, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_npc_open(G), unitBytes(0x2F, 1)));
    CHECK(sent(bot_npc_close(G), unitBytes(0x30, 1)));
    CHECK(sent(bot_npc_dialog(G, 76), {0x31, 0x44, 0x33, 0x22, 0x11, 76, 0, 0, 0}));
    CHECK(bot_npc_dialog(G, 0x10000) == 0);
    CHECK(sent(bot_npc_menu(G, 1, 0), {0x38, 1, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 0, 0, 0, 0}));
    CHECK(sent(bot_npc_menu(G, 4, 0x55), {0x38, 4, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_heard_welcome(0x9A), {0x4D, 0x9A, 0}));
    CHECK(sent(bot_move_npc(BOT_UNIT_MONSTER, G, 0x1234, 0x5678),
               {0x59, 1, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 0x78, 0x56, 0, 0, 0x34, 0x12, 0, 0}));
    CHECK(sent(bot_request_quest_status(), {0x40}));
    CHECK(sent(bot_quest_seen(5), {0x58, 5, 0}));
    CHECK(sent(bot_read_quest_item(G), {0x3E, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_cutscene_done(), {0x48}));
    CHECK(sent(bot_staff_in_orifice(G, 0x55, 3), {0x44, 0, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 3, 0, 0, 0}));
    CHECK(sent(bot_request_unit_update(BOT_UNIT_PLAYER, G), unitBytes(0x4B, 0)));
    CHECK(sent(bot_take_waypoint(G, 0x81), {0x49, 0x44, 0x33, 0x22, 0x11, 0x81, 0, 0, 0}));
    CHECK(bot_take_waypoint(G, -1) == 0);
    CHECK(sent(bot_respawn(), {0x41}));
    // Trade, repair, gamble, mercenary.
    CHECK(sent(bot_buy_item(G, 0x55, 2, 0, 300), {0x32, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 2, 0, 0, 0, 0x2C, 1, 0, 0}));
    CHECK(sent(bot_buy_item(G, 0x55, 0, 1, 0), {0x32, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 0, 0, 0, 0x80, 0, 0, 0, 0}));
    CHECK(sent(bot_sell_item(G, 0x55, 0), {0x33, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(sent(bot_identify_all(G), {0x34, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_repair(G, 0, 1), {0x35, 0x44, 0x33, 0x22, 0x11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80}));
    CHECK(sent(bot_repair(G, 0x55, 0), {0x35, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(sent(bot_hire_merc(G, 0x1234), {0x36, 0x44, 0x33, 0x22, 0x11, 0x34, 0x12, 0, 0}));
    CHECK(sent(bot_identify_gamble(G), {0x37, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_revive_merc(G), {0x62, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_merc_item(4), {0x61, 4, 0}));
    CHECK(sent(bot_merc_interact(G, BOT_UNIT_MONSTER, 0x55), {0x46, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 1, 0, 0, 0}));
    CHECK(sent(bot_merc_move(G, 0x1234, 0x5678), {0x47, 0x44, 0x33, 0x22, 0x11, 0x34, 0x12, 0, 0, 0x78, 0x56, 0, 0}));
    // Items: cursor, grid, body.
    CHECK(sent(bot_pickup_item_to_cursor(G), {0x16, 4, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 1, 0, 0, 0}));
    CHECK(sent(bot_drop_cursor_item(G), {0x17, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_item_to_grid(G, 3, 2, 4), {0x18, 0x44, 0x33, 0x22, 0x11, 3, 0, 0, 0, 2, 0, 0, 0, 4, 0, 0, 0}));
    CHECK(bot_item_to_grid(G, 0, 0, -1) == 0);
    CHECK(sent(bot_item_to_cursor(G), {0x19, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_equip(G, 4), {0x1A, 0x44, 0x33, 0x22, 0x11, 4, 0, 0, 0}));
    CHECK(bot_equip(G, 0) == 0 && bot_equip(G, 13) == 0);
    CHECK(sent(bot_equip_remove_opposite(G, 5), {0x1B, 0x44, 0x33, 0x22, 0x11, 5, 0, 0, 0}));
    CHECK(sent(bot_unequip(10), {0x1C, 10, 0}));
    CHECK(bot_unequip(0) == 0);
    CHECK(sent(bot_swap_equipped(G, 3), {0x1D, 0x44, 0x33, 0x22, 0x11, 3, 0, 0, 0}));
    CHECK(sent(bot_double_swap_equipped(G, 4), {0x1E, 0x44, 0x33, 0x22, 0x11, 4, 0, 0, 0}));
    CHECK(sent(bot_swap_cursor_grid(G, 0x55, 1, 2), {0x1F, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0}));
    CHECK(sent(bot_weapon_swap(), {0x60}));
    CHECK(sent(bot_drop_gold(G, 0x10203), {0x50, 0x44, 0x33, 0x22, 0x11, 3, 2, 1, 0}));
    CHECK(bot_drop_gold(G, 0) == 0);
    // Items: use, belt, stacks, sockets, cube.
    CHECK(sent(bot_use_potion(G), {0x26, 0x44, 0x33, 0x22, 0x11, 0, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(sent(bot_use_potion_on_merc(G), {0x26, 0x44, 0x33, 0x22, 0x11, 1, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(sent(bot_use_item_at(G, 0x1234, 0x5678), {0x20, 0x44, 0x33, 0x22, 0x11, 0x34, 0x12, 0, 0, 0x78, 0x56, 0, 0}));
    CHECK(sent(bot_use_item_on_item(G, 0x55), {0x27, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_stack_items(G, 0x55), {0x21, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_item_to_belt(G, 15), {0x23, 0x44, 0x33, 0x22, 0x11, 15, 0, 0, 0}));
    CHECK(bot_item_to_belt(G, 16) == 0);
    CHECK(sent(bot_belt_to_cursor(G), {0x24, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_swap_belt_item(G, 0x55), {0x25, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_item_to_belt_auto(G), {0x63, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_scroll_to_book(G, 0x55), {0x29, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_socket_item(G, 0x55), {0x28, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_item_to_cube(G, 0x55), {0x2A, 0x44, 0x33, 0x22, 0x11, 0x55, 0, 0, 0}));
    CHECK(sent(bot_click_button(BOT_BUTTON_CUBE_TRANSMUTE, 0), {0x4F, 24, 0, 0, 0, 0, 0}));
    CHECK(sent(bot_click_button(BOT_BUTTON_STASH_DEPOSIT, 0x12345), {0x4F, 20, 0, 0x01, 0, 0x45, 0x23}));
    CHECK(sent(bot_transmogrify_item(0xFFFFFFFF), {0x4C, 0xFF, 0xFF, 0xFF, 0xFF}));
    // Chat and party.
    CHECK(sent(bot_chat("hi", nullptr), {0x15, 1, 0, 'h', 'i', 0, 0, 0}));
    CHECK(sent(bot_chat("hi", "Bob"), {0x15, 1, 0, 'h', 'i', 0, 'B', 'o', 'b', 0, 0}));
    CHECK(bot_chat("", nullptr) == 0 && bot_chat(nullptr, nullptr) == 0 && bot_chat("x", "SixteenCharsName") == 0);
    CHECK(bot_chat(std::string(256, 'a').c_str(), nullptr) == 0);
    CHECK(bot_chat(std::string(255, 'a').c_str(), "FifteenCharName") == 1 && g_sent.size() == 3 + 256 + 16 + 1);
    CHECK(sent(bot_overhead_message("go"), {0x14, 0, 0, 'g', 'o', 0, 0, 0}));
    CHECK(sent(bot_emote(0x19), {0x3F, 0x19, 0}));
    CHECK(bot_emote(0x18) == 0 && bot_emote(0x21) == 0);
    CHECK(sent(bot_party_toggle(3, 1, G), {0x5D, 3, 1, 0x44, 0x33, 0x22, 0x11}));
    CHECK(sent(bot_party_action(6, G), {0x5E, 6, 0x44, 0x33, 0x22, 0x11}));
    CHECK(bot_party_action(10, G) == 0);
    // Without a sender nothing is sent and every wrapper returns 0.
    bot_set_sender(nullptr);
    g_sent.clear();
    CHECK(bot_chat("hi", nullptr) == 0 && bot_enter_game() == 0 && bot_npc_menu(G, 1, 0) == 0 && g_sent.empty());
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
    {  // live tail: every frame, event and walkable cell is handed out once, across a resetTimeline
        Replay all = sampleReplay();
        const std::vector<ReplayFrame> fr = all.frames();
        Replay l;
        l.trackTail(true);
        l.setLevelName(2, "Moor");
        const uint8_t row[] = {1, 2, 2, 0, 2};
        l.addCollision(2, -100, 50, 5, 1, row);
        l.setArrival(2, -95, 55);
        CHECK(l.takeTail(25).empty());  // no frame yet
        l.addFrame(fr[0]);
        std::string t = l.takeTail(25);
        CHECK(t.find("\"free\":[50,-99,2,50,-96,1]") != std::string::npos);  // runs y, x, length in engine coordinates
        CHECK(t.find("\"origin\":[0,0]") != std::string::npos);
        CHECK(t.find("\"x\":-95,\"y\":55") != std::string::npos);
        CHECK(t.find("\"label\":\"Spawn\"") != std::string::npos);
        CHECK(l.takeTail(25).empty());
        ReplayEvent k1;
        k1.t = 0.2; k1.levelId = 2; k1.kind = "kill"; k1.type = "Fallen";
        l.addEvent(k1);
        ReplayFrame f1 = fr[0]; f1.t = 0.5; f1.xp = 7;
        l.addFrame(f1);
        l.addCollision(2, -100, 50, 5, 1, row);  // nothing new on the map
        t = l.takeTail(25);
        CHECK(t.find("\"free\":[]") != std::string::npos);
        CHECK(t.find("\"xp\":7,\"x\"") != std::string::npos);
        k1.t = 0.3;
        l.addEvent(k1);
        l.attributeKillXp();  // the gain of the frame at 0.5 was given out: not a second time
        CHECK(l.events()[1].xp == 0);
        l.takeTail(25);
        l.resetTimeline();
        ReplayFrame f2 = f1; f2.t = 1.0; f2.levelId = 3; f2.x = 9;
        l.addFrame(f2);
        t = l.takeTail(25);
        CHECK(t.find("\"t\":1.00") != std::string::npos && t.find("\"t\":0.50") == std::string::npos);
        CHECK(t.find("\"id\":3") != std::string::npos);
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

// A town: the whole map is told as known, with its fixed places, in a stored replay and in the live tail.
static void testKnownLevel() {
    Replay r;
    r.trackTail(true);
    const std::vector<uint8_t> cells(40 * 40, 2);
    r.addCollision(1, 0, 0, 40, 40, cells.data());
    r.setLevelName(1, "Rogue Encampment");
    CHECK(!r.known(1));
    r.setKnown(1);
    CHECK(r.known(1));
    r.addPlace(1, 10, 10, "npc", "Akara");
    r.setArrival(1, 11, 11);  // at Akara's side: her mark stays
    r.addFrame({0, 1, 11, 11, 55, 55, 10, 10, 0, 1, {}});
    for (const std::string& json : {r.toJson("t", 25), r.takeTail(25)}) {
        CHECK(json.find("\"known\":1") != std::string::npos);
        CHECK(json.find("\"k\":\"npc\",\"label\":\"Akara\"") != std::string::npos);
    }
    CHECK(r.toJson("t", 25).find("Spawn") == std::string::npos);
}

int main(int argc, char** argv) {
    testKnownLevel();
    testActions();
    testAllPackets();
    testStatusNames();
    testItemKinds();
    testLevels();
    testPathing();
    testJsonEscape();
    testReplay(argc > 1 ? argv[1] : nullptr);
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
