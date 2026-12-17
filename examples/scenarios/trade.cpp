// Scenario "trade": buy and sell at Akara (single item and belt fill), repair at Charsi, gamble at Gheed and identify
// the gambled item, and ask Akara for Cain's identify service (refused: she is not Cain). In the Rogue Encampment.
// Packets: 0x38 0x32 0x33 0x34 0x35 0x37, with 0x13 0x2F 0x30 to open and close each NPC.
#include "common.h"

namespace {
// The cheapest store item of a kind (BotItemKind), or any when kind < 0; its GUID and price go to c.v.
bool pickStoreItem(Ctx& c, const char* npcKey, int kind, bool gamble) {
    BotStoreItem st[128];
    const int n = gamble ? bot_gamble_items(c.game, c.name, c.v[npcKey], st, 128) : bot_store_items(c.game, c.name, c.v[npcKey], st, 128);
    int best = -1;
    for (int i = 0; i < n; i++)
        if ((kind < 0 || st[i].kind == kind) && st[i].price > 0 && (best < 0 || st[i].price < st[best].price)) best = i;
    if (best < 0) return false;
    c.v["buy"] = st[best].id;
    c.v["price"] = (uint32_t)st[best].price;
    printf("[scenario] store item %s id=%u price=%d (of %d)\n", st[best].code, st[best].id, st[best].price, n);
    return true;
}
int itemCount(Ctx& c) {
    static BotItem is[128];
    return bot_items(c.game, c.name, is, 128);
}
}  // namespace

int main() {
    Scenario s;
    // A level 1 character holds at most 10000 gold in its bags (level x 10000); above that the engine refuses gambling and
    // belt fills as "cannot afford".
    s.push_back(setGold(10000));
    // An item to sell: a Hand Axe from the ground.
    s.push_back(dropCode("hax", 2, "sell"));
    s.push_back(pickUp("sell", false));
    // Akara: buy a scroll, sell it back, fill the belt with potions.
    s.push_back(teleportNear("teleport next to Akara", npcAt(kAkara, "akara"), 3));
    openNpc(s, "akara", kMenuTrade);
    s.push_back(until("0x38 Akara's store is open", [](Ctx& c) { return pickStoreItem(c, "akara", BIK_TP_SCROLL, false) || pickStoreItem(c, "akara", -1, false); },
                      kTicksPerSecond * 3));
    s.push_back(act("0x32 buy the item", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        c.v["items"] = (uint32_t)itemCount(c);
        bot_buy_item(c.v["akara"], c.v["buy"], 0, 0, (int)c.v["price"]);
    }, 1));
    s.push_back(until("0x32 the item was bought (gold went down)", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 3));
    s.push_back(act("0x33 sell the axe", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        bot_sell_item(c.v["akara"], c.v["sell"], 0);
    }, 1));
    s.push_back(until("0x33 the axe was sold (gold went up)", [](Ctx& c) { return stats(c).gold > (int)c.v["gold"]; }, kTicksPerSecond * 3));
    s.push_back(until("Akara sells potions", [](Ctx& c) { return pickStoreItem(c, "akara", BIK_HEALTH, false); }, 5, false));
    s.push_back(act("0x32 buy potions with the belt fill flag", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        if (c.v["buy"]) bot_buy_item(c.v["akara"], c.v["buy"], 0, 1, (int)c.v["price"]);
    }, 1));
    s.push_back(until("0x32 multibuy: gold went down", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 3, false));
    s.push_back(act("0x34 ask Akara to identify the bags: refused, only Cain does", [](Ctx& c) { bot_identify_all(c.v["akara"]); }, 6));
    s.push_back(act("0x30 close Akara", [](Ctx& c) { bot_npc_close(c.v["akara"]); }, 8));
    // Charsi: repair everything, then one item.
    s.push_back(teleportNear("teleport next to Charsi", npcAt(kCharsi, "charsi"), 3));
    openNpc(s, "charsi", kMenuTrade);
    s.push_back(until("0x38 Charsi's store is open", [](Ctx& c) { return pickStoreItem(c, "charsi", -1, false); }, kTicksPerSecond * 3));
    s.push_back(act("0x35 repair every item", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        c.v["cost"] = (uint32_t)stats(c).repairCost;
        bot_repair(c.v["charsi"], 0, 1);
    }, 1));
    // A level 1 character's start items are not damaged: the repair costs nothing and the check is soft.
    s.push_back(until("0x35 the repair was paid", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 2, false));
    s.push_back(act("0x35 repair one equipped item", [](Ctx& c) {
        static BotItem is[128];
        const int n = bot_items(c.game, c.name, is, 128);
        for (int i = 0; i < n; i++)
            if (is[i].loc == BIL_EQUIPPED) {
                bot_repair(c.v["charsi"], is[i].id, 0);
                return;
            }
    }, 8));
    s.push_back(act("0x30 close Charsi", [](Ctx& c) { bot_npc_close(c.v["charsi"]); }, 8));
    // Gheed: gamble the cheapest item, identify it.
    s.push_back(teleportNear("teleport next to Gheed", npcAt(kGheed, "gheed"), 3));
    openNpc(s, "gheed", kMenuGamble);
    s.push_back(until("0x38 Gheed's gamble list is open", [](Ctx& c) { return pickStoreItem(c, "gheed", -1, true); }, kTicksPerSecond * 3));
    s.push_back(act("0x32 gamble the item (tab 2)", [](Ctx& c) {
        c.v["gold"] = (uint32_t)stats(c).gold;
        bot_buy_item(c.v["gheed"], c.v["buy"], 2, 0, (int)c.v["price"]);
    }, 1));
    s.push_back(until("0x32 the item was gambled (gold went down)", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 3));
    // The gambled item gets a new GUID in the bags: the newest unidentified backpack item.
    s.push_back(act("0x37 identify the gambled item", [](Ctx& c) {
        static BotItem is[128];
        const int n = bot_items(c.game, c.name, is, 128);
        uint32_t id = 0;
        for (int i = 0; i < n; i++)
            if (is[i].loc == BIL_INVENTORY && is[i].unid && is[i].id > id) id = is[i].id;
        c.v["gambled"] = id;
        bot_identify_gamble(id);
    }, 1));
    s.push_back(until("0x37 the gambled item is identified", [](Ctx& c) {
        BotItem it;
        return c.v["gambled"] && findItem(c, c.v["gambled"], &it) && !it.unid;
    }, kTicksPerSecond * 2, false));
    s.push_back(act("0x30 close Gheed", [](Ctx& c) { bot_npc_close(c.v["gheed"]); }, 8));
    return scenario_main("trade: 0x38 0x32 0x33 0x34 0x35 0x37", s);
}
