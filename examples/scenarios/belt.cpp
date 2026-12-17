// Scenario "belt": potions between the ground, the belt, the cursor and the backpack, drinking one, a scroll into its
// tome, an identify scroll on a magic item, and the town portal tome used in Blood Moor.
// Packets: 0x16 0x23 0x24 0x25 0x63 0x26 0x29 0x27 0x20, with 0x18 0x19.
#include "common.h"

namespace {
bool at(Ctx& c, const char* key, int loc) {
    BotItem it;
    return findItem(c, c.v[key], &it) && it.loc == loc;
}
bool gone(Ctx& c, const char* key) {
    BotItem it;
    return !findItem(c, c.v[key], &it);
}
// Drops an item and picks it up into the bags (or the belt, for a potion).
void fetch(Scenario& s, const char* code, const char* key, int quality = 2) {
    s.push_back(dropCode(code, quality, key));
    s.push_back(pickUp(key, false));
}
}  // namespace

int main() {
    Scenario s;
    // Make room: drink the potions the character starts with in its belt (0x26).
    s.push_back({"0x26 empty the belt", [](Ctx& c) {
                     static BotItem is[128];
                     const int n = bot_items(c.game, c.name, is, 128);
                     int left = 0;
                     for (int i = 0; i < n; i++)
                         if (is[i].loc == BIL_BELT) {
                             left++;
                             if (c.t % 8 == 0) {
                                 bot_use_potion(is[i].id);
                                 break;
                             }
                         }
                     if (!left) return TASK_NEXT;
                     return c.t > kTicksPerSecond * 10 ? TASK_FAIL : TASK_RUN;
                 }});
    fetch(s, "hp1", "p1");
    s.push_back(until("0x16 the potion went to the belt", [](Ctx& c) { return at(c, "p1", BIL_BELT); }, 5));
    s.push_back(act("0x24 take the belt potion to the cursor", [](Ctx& c) { bot_belt_to_cursor(c.v["p1"]); }, 1));
    s.push_back(until("0x24 the potion is on the cursor", [](Ctx& c) { return at(c, "p1", BIL_CURSOR); }, kTicksPerSecond * 3));
    s.push_back(act("0x23 put it into belt slot 3", [](Ctx& c) { bot_item_to_belt(c.v["p1"], 3); }, 1));
    s.push_back(until("0x23 the potion is in the belt", [](Ctx& c) { return at(c, "p1", BIL_BELT); }, kTicksPerSecond * 3));
    // 0x25: a second potion on the cursor takes the place of the belt potion, which comes to the cursor.
    s.push_back(dropCode("mp1", 2, "p2"));
    s.push_back(pickUp("p2", true));
    s.push_back(act("0x25 swap the cursor potion with the belt potion", [](Ctx& c) { bot_swap_belt_item(c.v["p2"], c.v["p1"]); }, 1));
    s.push_back(until("0x25 the swap happened", [](Ctx& c) { return at(c, "p2", BIL_BELT) && at(c, "p1", BIL_CURSOR); }, kTicksPerSecond * 3));
    s.push_back(act("0x18 put the cursor potion into the backpack", [](Ctx& c) {
        int x = 0, y = 0;
        if (freeBackpackCell(c, 1, 1, &x, &y)) bot_item_to_grid(c.v["p1"], x, y, kPageBackpack);
    }, 1));
    s.push_back(until("0x18 the potion is in the backpack", [](Ctx& c) { return at(c, "p1", BIL_INVENTORY); }, kTicksPerSecond * 3));
    s.push_back(act("0x63 move the backpack potion to the belt", [](Ctx& c) { bot_item_to_belt_auto(c.v["p1"]); }, 1));
    s.push_back(until("0x63 the potion is in the belt", [](Ctx& c) { return at(c, "p1", BIL_BELT); }, kTicksPerSecond * 3));
    s.push_back(act("lower life", [](Ctx& c) { bot_set_vitals(c.game, c.name, 1, -1); }, 2));
    s.push_back(act("0x26 drink the healing potion", [](Ctx& c) { bot_use_potion(c.v["p1"]); }, 1));
    s.push_back(until("0x26 the potion was drunk", [](Ctx& c) { return gone(c, "p1"); }, kTicksPerSecond * 3));
    // A scroll of town portal into a tome of town portal.
    fetch(s, "tbk", "tome");
    // Picked up into the bags, the scroll would go into the tome by itself: take it onto the cursor instead.
    s.push_back(act("note the tome's count", [](Ctx& c) {
        BotItem it;
        c.v["tomeQty"] = findItem(c, c.v["tome"], &it) ? (uint32_t)it.qty : 0;
    }, 1));
    s.push_back(dropCode("tsc", 2, "scroll"));
    s.push_back(pickUp("scroll", true));
    s.push_back(act("0x29 put the scroll into the tome", [](Ctx& c) { bot_scroll_to_book(c.v["scroll"], c.v["tome"]); }, 1));
    s.push_back(until("0x29 the tome holds one more scroll", [](Ctx& c) {
        BotItem it;
        return gone(c, "scroll") && findItem(c, c.v["tome"], &it) && it.qty > (int)c.v["tomeQty"];
    }, kTicksPerSecond * 3));
    // An identify scroll on an unidentified magic item.
    s.push_back({"drop a magic item", [](Ctx& c) {
                     const uint32_t g = bot_drop_item(c.game, c.name, 4);
                     c.v["magic"] = g;
                     return g ? TASK_NEXT : TASK_FAIL;
                 }});
    s.push_back(pickUp("magic", false));
    fetch(s, "isc", "id");
    // The first 0x27 only arms the scroll (the client's identify cursor), the second one reads it.
    s.push_back({"0x27 read the identify scroll on the item", [](Ctx& c) {
                     if (c.t % 12 == 0 && c.t < 48) bot_use_item_on_item(c.v["magic"], c.v["id"]);
                     BotItem it;
                     const bool ok = findItem(c, c.v["magic"], &it) && !it.unid;
                     if (ok || c.t >= kTicksPerSecond * 3) {
                         check(c, "0x27 the item is identified", ok);
                         return ok ? TASK_NEXT : TASK_FAIL;
                     }
                     return TASK_RUN;
                 }});
    // The tome of town portal, used out of town at the player's own cell, opens a portal.
    s.push_back(warpTo(kBloodMoor));
    s.push_back(act("0x20 use the tome of town portal", [](Ctx& c) { bot_use_item_at(c.v["tome"], c.me.x, c.me.y); }, 1));
    s.push_back(until("0x20 a town portal opened", [](Ctx& c) {
        BotObject o;
        return findObject(c, kObjTownPortal, &o, 15);
    }, kTicksPerSecond * 4));
    return scenario_main("belt: 0x16 0x23 0x24 0x25 0x63 0x26 0x29 0x27 0x20", s);
}
