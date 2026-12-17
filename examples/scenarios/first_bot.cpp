// The bot of the tutorial docs/FIRST_BOT.md: walk to Akara, open her store, buy the cheapest healing potion, check
// that the gold went down, and say so in the chat.
#include "common.h"

int main() {
    Scenario s;
    // 0. A new character has no gold: give it some (a world change for tests, not a packet).
    s.push_back(setGold(1000));
    // 1. Find Akara (a town NPC is a monster of class 148) and walk to her.
    s.push_back(teleportNear("get within 15 cells of Akara", npcAt(kAkara, "akara"), 15, 10));
    s.push_back(act("walk to Akara", [](Ctx& c) { bot_walk_to_unit(BOT_UNIT_MONSTER, c.v["akara"]); }, 1));
    s.push_back(until("next to Akara", [](Ctx& c) {
        BotMonster m;
        return findMonster(c, kAkara, &m) && dist2(c.me.x, c.me.y, m.x, m.y) <= 25;
    }, kTicksPerSecond * 10));
    // 2. Open her store: interact, start the dialogue, choose "Trade".
    openNpc(s, "akara", kMenuTrade);
    // 3. Pick the cheapest healing potion of the store.
    s.push_back(until("the store lists a healing potion", [](Ctx& c) {
        BotStoreItem st[128];
        const int n = bot_store_items(c.game, c.name, c.v["akara"], st, 128);
        int best = -1;
        for (int i = 0; i < n; i++)
            if (st[i].kind == BIK_HEALTH && (best < 0 || st[i].price < st[best].price)) best = i;
        if (best < 0) return false;
        c.v["potion"] = st[best].id;
        c.v["price"] = (uint32_t)st[best].price;
        return true;
    }, kTicksPerSecond * 3));
    // 4. Buy it and check the gold.
    s.push_back(act("buy the potion", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        bot_buy_item(c.v["akara"], c.v["potion"], 0, 0, (int)c.v["price"]);
    }, 1));
    s.push_back(until("the gold went down", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 3));
    // 5. Close the store and tell everyone.
    s.push_back(act("close the store", [](Ctx& c) { bot_npc_close(c.v["akara"]); }, 6));
    s.push_back(act("say it", [](Ctx& c) {
        char line[64];
        snprintf(line, sizeof line, "bought a potion for %u gold", c.v["price"]);
        bot_chat(line, nullptr);
    }, 6));
    return scenario_main("first_bot: buy a healing potion from Akara", s);
}
