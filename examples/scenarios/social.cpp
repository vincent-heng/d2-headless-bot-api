// Scenario "social": chat to everyone and whisper, the overhead text, an emote, the party screen packets (about the
// bot itself: the server refuses them without a second player), and leaving the game. In the Rogue Encampment.
// Packets: 0x15 0x14 0x3F 0x5D 0x5E, and 0x68 0x6B 0x69 from the harness.
#include "common.h"

int main() {
    Scenario s;
    // The server echoes a chat line to the sender as server packet 0x26 (game chat).
    s.push_back(act("0x15 say hello to everyone", [](Ctx& c) {
        c.v["n26"] = (uint32_t)c.received[0x26];
        bot_chat("hello from the scenario bot", nullptr);
    }, 1));
    s.push_back(until("0x15 the server sent the chat line back", [](Ctx& c) { return c.received[0x26] > (int)c.v["n26"]; }, kTicksPerSecond * 2));
    s.push_back(act("0x15 whisper to the bot itself", [](Ctx& c) {
        c.v["n26"] = (uint32_t)c.received[0x26];
        bot_chat("a whisper", c.name);
    }, 1));
    s.push_back(until("0x15 the whisper came through", [](Ctx& c) { return c.received[0x26] > (int)c.v["n26"]; }, kTicksPerSecond * 2, false));
    s.push_back(act("0x14 overhead text", [](Ctx&) { bot_overhead_message("over my head"); }, 8));
    s.push_back(act("0x3F emote 0x19", [](Ctx&) { bot_emote(0x19); }, 8));
    s.push_back(act("0x5D party switch about the bot itself: refused", [](Ctx& c) { bot_party_toggle(1, 1, c.me.uid); }, 6));
    s.push_back(act("0x5E party invitation to the bot itself: refused", [](Ctx& c) { bot_party_action(6, c.me.uid); }, 6));
    s.push_back(until("still in the game", [](Ctx& c) { BotSelf me; return bot_self(c.game, c.name, &me) == 1; }, 5));
    return scenario_main("social: 0x15 0x14 0x3F 0x5D 0x5E 0x68 0x6B 0x69", s);
}
