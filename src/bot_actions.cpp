// Actions of the bot API (see bot_api.h): each one builds a client packet and hands it to the sender
// installed by the host. No engine headers: this file builds with any C++17 compiler. Packet layouts,
// sizes and handlers are cited in docs/API_NOTES.md (section "Actions"); tests/packet_coverage.py reads the
// opcode of every wrapper from its `Packet p(0xNN, size)` line, so keep that form.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "bot_api.h"

namespace {
BotSendFn g_send = nullptr;

// A fixed-size packet: opcode, then little-endian fields at the given offsets, the rest zero.
struct Packet {
    uint8_t b[40] = {};
    size_t n;
    Packet(uint8_t op, size_t size) : n(size) { b[0] = op; }
    Packet& u8(size_t at, uint32_t v) {
        b[at] = (uint8_t)v;
        return *this;
    }
    Packet& u16(size_t at, uint32_t v) {
        b[at] = (uint8_t)v;
        b[at + 1] = (uint8_t)(v >> 8);
        return *this;
    }
    Packet& u32(size_t at, uint32_t v) {
        u16(at, v);
        return u16(at + 2, v >> 16);
    }
    int send() const {
        if (!g_send) return 0;
        g_send(b, n);
        return 1;
    }
};

int unitPacket(uint8_t op, int unitType, uint32_t guid) {
    if (unitType < 0 || unitType > BOT_UNIT_WARP) return 0;
    return Packet(op, 9).u32(1, (uint32_t)unitType).u32(5, guid).send();
}
int xyPacket(uint8_t op, int x, int y) { return Packet(op, 5).u16(1, (uint32_t)x).u16(3, (uint32_t)y).send(); }

// 0x14 and 0x15 carry NUL-terminated strings; the network layer frames them by their three strings
// (D2Net/Src/Server.cpp GetOutgoingPacketSizeFromTableAndVariableSize), so a third, empty string ends the packet.
int stringPacket(const uint8_t* head, size_t headLen, const char* a, const char* b) {
    const size_t la = a ? strlen(a) : 0, lb = b ? strlen(b) : 0;
    uint8_t m[4 + 256 + 16 + 3];
    if (headLen > 4 || la < 1 || la > 255 || lb > 15) return 0;
    size_t n = 0;
    memcpy(m, head, headLen);
    n = headLen;
    memcpy(m + n, a, la + 1);
    n += la + 1;
    if (lb) memcpy(m + n, b, lb);
    n += lb;
    m[n++] = 0;
    m[n++] = 0;
    if (!g_send) return 0;
    g_send(m, n);
    return 1;
}
}  // namespace

extern "C" {

void bot_set_sender(BotSendFn fn) { g_send = fn; }

// ---- Joining and leaving (D2Game/Game/CCmd.cpp, D2Client/Game/Msg.h:64 D2GSPacketClt0x68) ----
int bot_game_logon(uint32_t joinHash, uint16_t gameId, uint8_t charClass, const char* charName) {
    const size_t len = charName ? strlen(charName) : 0;
    if (len < 2 || len > 15) return 0;
    Packet p(0x68, 37);
    p.u32(1, joinHash).u16(5, gameId).u8(7, charClass).u8(8, 0x0e);
    memcpy(p.b + 0x15, charName, len);
    return p.send();
}
int bot_enter_game(void) { return Packet(0x6B, 1).send(); }
int bot_leave_game(void) { return Packet(0x69, 1).send(); }

// ---- Movement ----
int bot_walk_to(int x, int y) { return xyPacket(0x01, x, y); }
int bot_walk_to_unit(int unitType, uint32_t guid) { return unitPacket(0x02, unitType, guid); }
int bot_move_to(int x, int y) {
    Packet p(0x03, 5);
    return p.u16(1, (uint32_t)x).u16(3, (uint32_t)y).send();
}
int bot_run_to_unit(int unitType, uint32_t guid) { return unitPacket(0x04, unitType, guid); }
int bot_start_running(void) { return Packet(0x53, 1).send(); }
int bot_stop_running(void) { return Packet(0x54, 1).send(); }
int bot_sync_position(int x, int y) { return xyPacket(0x5F, x, y); }
int bot_keepalive(void) { return Packet(0x0B, 1).send(); }

// ---- Skills ----
int bot_select_skill(int skillId, int left, uint32_t owner) {
    if (skillId < 0) return 0;
    Packet p(0x3C, 9);
    return p.u32(1, (uint32_t)skillId | (left ? 0x80000000u : 0u)).u32(5, owner).send();
}
int bot_attack_unit(uint32_t guid) {
    Packet p(0x06, 9);
    return p.u32(1, BOT_UNIT_MONSTER).u32(5, guid).send();
}
int bot_left_skill_at(int x, int y) { return xyPacket(0x05, x, y); }
int bot_left_skill_on_unit(int unitType, uint32_t guid) { return unitPacket(0x06, unitType, guid); }
int bot_left_skill_on_unit_hold(int unitType, uint32_t guid) { return unitPacket(0x07, unitType, guid); }
int bot_left_skill_at_repeat(int x, int y) { return xyPacket(0x08, x, y); }
int bot_left_skill_on_unit_repeat(int unitType, uint32_t guid) { return unitPacket(0x09, unitType, guid); }
int bot_left_skill_on_unit_hold_repeat(int unitType, uint32_t guid) { return unitPacket(0x0A, unitType, guid); }
int bot_right_skill_at(int x, int y) { return xyPacket(0x0C, x, y); }
int bot_right_skill_on_unit(int unitType, uint32_t guid) { return unitPacket(0x0D, unitType, guid); }
int bot_right_skill_on_unit_hold(int unitType, uint32_t guid) { return unitPacket(0x0E, unitType, guid); }
int bot_right_skill_at_repeat(int x, int y) { return xyPacket(0x0F, x, y); }
int bot_right_skill_on_unit_repeat(int unitType, uint32_t guid) { return unitPacket(0x10, unitType, guid); }
int bot_right_skill_on_unit_hold_repeat(int unitType, uint32_t guid) { return unitPacket(0x11, unitType, guid); }
int bot_stop_channel_skill(void) { return Packet(0x12, 1).send(); }
int bot_skill_point(int skillId) {
    if (skillId < 0 || skillId > 0xFFFF) return 0;
    return Packet(0x3B, 3).u16(1, (uint32_t)skillId).send();
}
int bot_stat_points(int stat, int count) {
    if (stat < 0 || stat > 15 || count < 1 || count > 100) return 0;
    return Packet(0x3A, 3).u8(1, (uint32_t)stat).u8(2, (uint32_t)(count - 1)).send();
}
int bot_set_hotkey(int hotkey, int skillId, int left, uint32_t owner) {
    if (hotkey < 0 || hotkey > 15 || skillId < -1 || skillId > 0x7FFE) return 0;
    const uint32_t skill = skillId < 0 ? 0x7FFFu : (uint32_t)skillId;
    Packet p(0x51, 9);
    return p.u32(1, skill | (left ? 0x8000u : 0u) | ((uint32_t)hotkey << 16)).u32(5, owner).send();
}

// ---- Units, objects and NPCs ----
int bot_interact(int unitType, uint32_t guid) { return unitPacket(0x13, unitType, guid); }
int bot_activate_object(uint32_t guid) { return Packet(0x3D, 5).u32(1, guid).send(); }
// 0x2F and 0x30 read the NPC GUID at offset 5; offset 1 is not read. The unit type (1) is sent there, as the host did.
int bot_npc_open(uint32_t npc) {
    Packet p(0x2F, 9);
    return p.u32(1, BOT_UNIT_MONSTER).u32(5, npc).send();
}
int bot_npc_close(uint32_t npc) {
    Packet p(0x30, 9);
    return p.u32(1, BOT_UNIT_MONSTER).u32(5, npc).send();
}
int bot_npc_dialog(uint32_t npc, int message) {
    if (message < 0 || message > 0xFFFF) return 0;
    return Packet(0x31, 9).u32(1, npc).u16(5, (uint32_t)message).send();
}
// 0x38: the handler reads the menu at offset 1 and the NPC at offset 5 (range check and UseMenu(game, unit, menu, npc, item)).
int bot_npc_menu(uint32_t npc, int menu, uint32_t item) {
    Packet p(0x38, 13);
    return p.u32(1, (uint32_t)menu).u32(5, npc).u32(9, item).send();
}
int bot_heard_welcome(int npcClassId) {
    if (npcClassId < 0 || npcClassId > 0xFFFF) return 0;
    return Packet(0x4D, 3).u16(1, (uint32_t)npcClassId).send();
}
// 0x59: offset 9 becomes AI argument 2 and offset 13 AI argument 3, named y and x in the engine header.
int bot_move_npc(int unitType, uint32_t guid, int x, int y) {
    if (unitType < 0 || unitType > BOT_UNIT_WARP) return 0;
    Packet p(0x59, 17);
    return p.u32(1, (uint32_t)unitType).u32(5, guid).u32(9, (uint32_t)y).u32(13, (uint32_t)x).send();
}
int bot_request_quest_status(void) { return Packet(0x40, 1).send(); }
int bot_quest_seen(int questId) {
    if (questId < 0 || questId > 0xFFFF) return 0;
    return Packet(0x58, 3).u16(1, (uint32_t)questId).send();
}
int bot_read_quest_item(uint32_t item) { return Packet(0x3E, 5).u32(1, item).send(); }
int bot_cutscene_done(void) { return Packet(0x48, 1).send(); }
int bot_staff_in_orifice(uint32_t object, uint32_t staff, int mode) {
    Packet p(0x44, 17);
    return p.u32(5, object).u32(9, staff).u16(13, (uint32_t)mode).send();
}
int bot_request_unit_update(int unitType, uint32_t guid) { return unitPacket(0x4B, unitType, guid); }
int bot_take_waypoint(uint32_t waypoint, int levelId) {
    if (levelId < 0 || levelId > 0xFFFF) return 0;
    return Packet(0x49, 9).u32(1, waypoint).u16(5, (uint32_t)levelId).send();
}
int bot_respawn(void) { return Packet(0x41, 1).send(); }

// ---- Trade, repair, gamble, mercenary ----
// 0x32 flags: low 16 bits = tab (0 store, 2 gamble), bit 31 = multibuy.
int bot_buy_item(uint32_t npc, uint32_t item, int tab, int multibuy, int cost) {
    if (tab < 0 || tab > 0xFFFF) return 0;
    Packet p(0x32, 17);
    return p.u32(1, npc).u32(5, item).u32(9, (multibuy ? 0x80000000u : 0u) | (uint32_t)tab).u32(13, (uint32_t)cost).send();
}
int bot_sell_item(uint32_t npc, uint32_t item, int mode) {
    if (mode < 0 || mode > 0xFFFF) return 0;
    Packet p(0x33, 17);
    return p.u32(1, npc).u32(5, item).u16(9, (uint32_t)mode).send();
}
int bot_identify_all(uint32_t npc) { return Packet(0x34, 5).u32(1, npc).send(); }
// 0x35: [npc][item][u16 unused][pad 2][flags]: flags bit 31 = repair all.
int bot_repair(uint32_t npc, uint32_t item, int all) {
    Packet p(0x35, 17);
    return p.u32(1, npc).u32(5, item).u32(13, all ? 0x80000000u : 0u).send();
}
int bot_hire_merc(uint32_t npc, int nameId) {
    if (nameId < 0 || nameId > 0xFFFF) return 0;
    return Packet(0x36, 9).u32(1, npc).u16(5, (uint32_t)nameId).send();
}
int bot_identify_gamble(uint32_t item) { return Packet(0x37, 5).u32(1, item).send(); }
int bot_revive_merc(uint32_t npc) { return Packet(0x62, 5).u32(1, npc).send(); }
int bot_merc_item(int bodyLoc) {
    if (bodyLoc < 0 || bodyLoc > 0xFFFF) return 0;
    return Packet(0x61, 3).u16(1, (uint32_t)bodyLoc).send();
}
// 0x46: offset 1 is checked to be the player's mercenary, offset 5 and 9 are the target GUID and unit type.
int bot_merc_interact(uint32_t merc, int unitType, uint32_t guid) {
    if (unitType < 0 || unitType > BOT_UNIT_WARP) return 0;
    Packet p(0x46, 13);
    return p.u32(1, merc).u32(5, guid).u32(9, (uint32_t)unitType).send();
}
// 0x47: [merc][x u16][pad 2][y u16][pad 2].
int bot_merc_move(uint32_t merc, int x, int y) {
    Packet p(0x47, 13);
    return p.u32(1, merc).u16(5, (uint32_t)x).u16(9, (uint32_t)y).send();
}

// ---- Items: cursor, grid, body ----
int bot_pickup_item(uint32_t guid) {
    Packet p(0x16, 13);
    return p.u32(1, BOT_UNIT_ITEM).u32(5, guid).send();
}
int bot_pickup_item_to_cursor(uint32_t guid) {
    Packet p(0x16, 13);
    return p.u32(1, BOT_UNIT_ITEM).u32(5, guid).u32(9, 1).send();
}
int bot_drop_cursor_item(uint32_t guid) { return Packet(0x17, 5).u32(1, guid).send(); }
int bot_item_to_grid(uint32_t guid, int x, int y, int page) {
    if (page < 0) return 0;
    Packet p(0x18, 17);
    return p.u32(1, guid).u32(5, (uint32_t)x).u32(9, (uint32_t)y).u32(13, (uint32_t)page).send();
}
int bot_item_to_cursor(uint32_t guid) { return Packet(0x19, 5).u32(1, guid).send(); }
int bot_equip(uint32_t guid, int bodyLoc) {
    if (bodyLoc < 1 || bodyLoc > 12) return 0;
    return Packet(0x1A, 9).u32(1, guid).u32(5, (uint32_t)bodyLoc).send();
}
int bot_equip_remove_opposite(uint32_t guid, int bodyLoc) {
    if (bodyLoc < 1 || bodyLoc > 12) return 0;
    return Packet(0x1B, 9).u32(1, guid).u32(5, (uint32_t)bodyLoc).send();
}
int bot_unequip(int bodyLoc) {
    if (bodyLoc < 1 || bodyLoc > 12) return 0;
    return Packet(0x1C, 3).u16(1, (uint32_t)bodyLoc).send();
}
int bot_swap_equipped(uint32_t guid, int bodyLoc) {
    if (bodyLoc < 1 || bodyLoc > 12) return 0;
    return Packet(0x1D, 9).u32(1, guid).u32(5, (uint32_t)bodyLoc).send();
}
int bot_double_swap_equipped(uint32_t guid, int bodyLoc) {
    if (bodyLoc < 1 || bodyLoc > 12) return 0;
    return Packet(0x1E, 9).u32(1, guid).u32(5, (uint32_t)bodyLoc).send();
}
int bot_swap_cursor_grid(uint32_t cursorItem, uint32_t gridItem, int x, int y) {
    Packet p(0x1F, 17);
    return p.u32(1, cursorItem).u32(5, gridItem).u32(9, (uint32_t)x).u32(13, (uint32_t)y).send();
}
int bot_weapon_swap(void) { return Packet(0x60, 1).send(); }
int bot_drop_gold(uint32_t self, int amount) {
    if (amount < 1) return 0;
    return Packet(0x50, 9).u32(1, self).u32(5, (uint32_t)amount).send();
}

// ---- Items: use, belt, stacks, sockets, cube ----
// 0x26 use item at the player's coordinates: [item][arg][unused]; arg != 0 gives the potion to the mercenary.
// Packet 0x20 is for scrolls, tomes and quest items and fails its x,y range check with zero coordinates, so it
// never consumes a belt potion.
int bot_use_potion(uint32_t item) { return Packet(0x26, 13).u32(1, item).send(); }
int bot_use_potion_on_merc(uint32_t item) { return Packet(0x26, 13).u32(1, item).u32(5, 1).send(); }
int bot_use_item_at(uint32_t item, int x, int y) {
    Packet p(0x20, 13);
    return p.u32(1, item).u32(5, (uint32_t)x).u32(9, (uint32_t)y).send();
}
int bot_use_item_on_item(uint32_t target, uint32_t used) { return Packet(0x27, 9).u32(1, target).u32(5, used).send(); }
int bot_stack_items(uint32_t item, uint32_t into) { return Packet(0x21, 9).u32(1, item).u32(5, into).send(); }
int bot_item_to_belt(uint32_t item, int slot) {
    if (slot < 0 || slot > 15) return 0;
    return Packet(0x23, 9).u32(1, item).u32(5, (uint32_t)slot).send();
}
int bot_belt_to_cursor(uint32_t item) { return Packet(0x24, 5).u32(1, item).send(); }
int bot_swap_belt_item(uint32_t cursorItem, uint32_t beltItem) { return Packet(0x25, 9).u32(1, cursorItem).u32(5, beltItem).send(); }
int bot_item_to_belt_auto(uint32_t item) { return Packet(0x63, 5).u32(1, item).send(); }
int bot_scroll_to_book(uint32_t scroll, uint32_t book) { return Packet(0x29, 9).u32(1, scroll).u32(5, book).send(); }
int bot_socket_item(uint32_t cursorItem, uint32_t target) { return Packet(0x28, 9).u32(1, cursorItem).u32(5, target).send(); }
int bot_item_to_cube(uint32_t item, uint32_t cube) { return Packet(0x2A, 9).u32(1, item).u32(5, cube).send(); }
// 0x4F: [button u16][u16][u16]. The handler reads the amount as (u16 at offset 3) << 16 | (u16 at offset 5), so the
// high word of the amount goes at offset 3 and the low word at offset 5.
int bot_click_button(int button, int param) {
    if (button < 0 || button > 0xFFFF) return 0;
    const uint32_t v = (uint32_t)param;
    return Packet(0x4F, 7).u16(1, (uint32_t)button).u16(3, v >> 16).u16(5, v & 0xFFFF).send();
}
int bot_transmogrify_item(uint32_t item) { return Packet(0x4C, 5).u32(1, item).send(); }

// ---- Chat and party ----
// 0x15: [type u8 = 1][locale u8 = 0][message\0][target\0][\0]; the handler copies the message from offset 3.
int bot_chat(const char* message, const char* target) {
    const uint8_t head[3] = {0x15, 1, 0};
    return stringPacket(head, sizeof head, message, target);
}
// 0x14: [u8 0][locale u8 = 0][message\0][\0][\0].
int bot_overhead_message(const char* message) {
    const uint8_t head[3] = {0x14, 0, 0};
    return stringPacket(head, sizeof head, message, nullptr);
}
int bot_emote(int emoteId) {
    if (emoteId < 0x19 || emoteId > 0x20) return 0;
    return Packet(0x3F, 3).u16(1, (uint32_t)emoteId).send();
}
int bot_party_toggle(int action, int on, uint32_t player) {
    if (action < 0 || action > 9) return 0;
    return Packet(0x5D, 7).u8(1, (uint32_t)action).u8(2, on ? 1u : 0u).u32(3, player).send();
}
int bot_party_action(int action, uint32_t player) {
    if (action < 0 || action > 9) return 0;
    return Packet(0x5E, 6).u8(1, (uint32_t)action).u32(2, player).send();
}

}  // extern "C"
