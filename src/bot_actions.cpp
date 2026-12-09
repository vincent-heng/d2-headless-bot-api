// Bot API actions: build client packets and hand them to the sender installed by the host (see bot_api.h).
// Packet layouts are cited in docs/API_NOTES.md.
#include <cstdint>
#include <cstddef>
#include "bot_api.h"

static BotSendFn g_send;
void bot_set_sender(BotSendFn fn) { g_send = fn; }
void bot_move_to(int x, int y) { uint8_t m[5] = {0x03, (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8)}; g_send(m, sizeof m); }
static void sendUnit(uint8_t op, uint32_t guid) {
    uint8_t m[9] = {op, 1, 0, 0, 0, (uint8_t)guid, (uint8_t)(guid >> 8), (uint8_t)(guid >> 16), (uint8_t)(guid >> 24)};
    g_send(m, sizeof m);
}
void bot_attack_unit(uint32_t guid) { sendUnit(0x06, guid); }
// 0x26 use item at player coordinates: [op][guid][arg 0][unk 0] (PlayerMsg.cpp SCMD_0x26), the potion path.
// 0x20 is for scrolls, books and quest items and fails the x,y range check with zero coordinates, so it never consumes a belt potion.
void bot_use_potion(uint32_t item) {
    uint8_t m[13] = {0x26, (uint8_t)item, (uint8_t)(item >> 8), (uint8_t)(item >> 16), (uint8_t)(item >> 24)};
    g_send(m, sizeof m);
}

