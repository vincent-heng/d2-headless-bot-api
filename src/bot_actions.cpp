// Actions of the bot API (see bot_api.h): each one builds a client packet and hands it to the sender
// installed by the host. No engine headers: this file builds with any C++17 compiler. Packet layouts
// are cited in docs/API_NOTES.md.
#include <cstddef>
#include <cstdint>

#include "bot_api.h"

namespace {
BotSendFn g_send = nullptr;

int send(const uint8_t* data, size_t size) {
    if (!g_send) return 0;
    g_send(data, size);
    return 1;
}

void putU16(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void putU32(uint8_t* p, uint32_t v) {
    putU16(p, v);
    putU16(p + 2, v >> 16);
}
}  // namespace

extern "C" void bot_set_sender(BotSendFn fn) { g_send = fn; }

// 0x03 run to location: [0x03][x u16][y u16].
extern "C" int bot_move_to(int x, int y) {
    uint8_t m[5] = {0x03};
    putU16(m + 1, (uint32_t)x);
    putU16(m + 3, (uint32_t)y);
    return send(m, sizeof m);
}

// 0x06 left skill on entity: [0x06][unit type u32 = 1 (monster)][guid u32].
extern "C" int bot_attack_unit(uint32_t guid) {
    uint8_t m[9] = {0x06};
    putU32(m + 1, 1);
    putU32(m + 5, guid);
    return send(m, sizeof m);
}

// 0x16 pick up item: [0x16][unit type u32 = 4 (item)][guid u32][param u32 = 0], 13 bytes
// (D2GSPacketClt0x16_PickUpItem, D2Game/Player/PlayerMsg.h:226).
extern "C" int bot_pickup_item(uint32_t guid) {
    uint8_t m[13] = {0x16};
    putU32(m + 1, 4);
    putU32(m + 5, guid);
    return send(m, sizeof m);
}

// 0x26 use item at player coordinates: [0x26][item guid u32][arg i32 = 0][unused u32 = 0], 13 bytes
// (D2Game/Player/PlayerMsg.h:355). Packet 0x20 is for scrolls, tomes and quest items and fails its
// x,y range check with zero coordinates, so it never consumes a belt potion.
extern "C" int bot_use_potion(uint32_t item) {
    uint8_t m[13] = {0x26};
    putU32(m + 1, item);
    return send(m, sizeof m);
}
