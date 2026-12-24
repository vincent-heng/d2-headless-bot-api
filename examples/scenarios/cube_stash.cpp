// Scenario "cube_stash": the Horadric Cube (open it, put three chipped gems in, transmute, close), the stash (deposit
// and withdraw gold, store an item), and a gem into a socketed item. In the Rogue Encampment.
// Packets: 0x20 0x2A 0x18 (cube and stash pages) 0x4F (cube and stash buttons) 0x28, with 0x13 0x16 0x19.
#include "common.h"

namespace {
bool page(Ctx& c, const char* key, int p) {
    BotItem it;
    return findItem(c, c.v[key], &it) && it.loc == BIL_INVENTORY && it.page == p;
}
bool onCursor(Ctx& c, const char* key) {
    BotItem it;
    return cursorItem(c, &it) && it.id == c.v[key];
}
void fetch(Scenario& s, const char* code, const char* key) {
    s.push_back(dropCode(code, 2, key));
    s.push_back(pickUp(key, false));
}
void toCursor(Scenario& s, const char* key) {
    s.push_back(act(std::string("0x19 take ") + key + " to the cursor", [key](Ctx& c) { bot_item_to_cursor(c.v[key]); }, 1));
    s.push_back(until(std::string("0x19 ") + key + " is on the cursor", [key](Ctx& c) { return onCursor(c, key); }, kTicksPerSecond * 3));
}
int countCode(Ctx& c, const char* code) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    int k = 0;
    for (int i = 0; i < n; i++)
        if (strcmp(is[i].code, code) == 0) k++;
    return k;
}
}  // namespace

int main() {
    Scenario s;
    fetch(s, "box", "cube");
    fetch(s, "gcv", "g1");
    fetch(s, "gcv", "g2");
    fetch(s, "gcv", "g3");
    s.push_back(act("0x20 open the cube", [](Ctx& c) { bot_use_item_at(c.v["cube"], c.me.x, c.me.y); }, 10));
    toCursor(s, "g1");
    s.push_back(act("0x2A put the gem into the cube", [](Ctx& c) { bot_item_to_cube(c.v["g1"], c.v["cube"]); }, 1));
    s.push_back(until("0x2A the gem is in the cube", [](Ctx& c) { return page(c, "g1", kPageCube); }, kTicksPerSecond * 3));
    toCursor(s, "g2");
    s.push_back(act("0x18 put the gem into cube cell (1, 0)", [](Ctx& c) { bot_item_to_grid(c.v["g2"], 1, 0, kPageCube); }, 1));
    s.push_back(until("0x18 the gem is in the cube", [](Ctx& c) { return page(c, "g2", kPageCube); }, kTicksPerSecond * 3));
    toCursor(s, "g3");
    s.push_back(act("0x2A put the third gem into the cube", [](Ctx& c) { bot_item_to_cube(c.v["g3"], c.v["cube"]); }, 1));
    s.push_back(until("0x2A the third gem is in the cube", [](Ctx& c) { return page(c, "g3", kPageCube); }, kTicksPerSecond * 3));
    // Three chipped gems of one kind make one flawed gem of that kind (CubeMain.txt).
    s.push_back(act("0x4F press transmute", [](Ctx&) { bot_click_button(BOT_BUTTON_CUBE_TRANSMUTE, 0); }, 1));
    s.push_back(until("0x4F transmute made a flawed amethyst", [](Ctx& c) { return countCode(c, "gfv") == 1 && countCode(c, "gcv") == 0; }, kTicksPerSecond * 3));
    // The gem leaves the cube while it is open, for the socket below.
    s.push_back({"0x18 take the flawed amethyst out of the cube", [](Ctx& c) {
                     BotItem it;
                     if (c.t == 0) {
                         if (!findItemCode(c, "gfv", BIL_INVENTORY, &it)) return TASK_FAIL;
                         c.v["gem"] = it.id;
                         bot_item_to_cursor(it.id);
                     }
                     if (c.t == 10) {
                         int x = 0, y = 0;
                         if (freeBackpackCell(c, 1, 1, &x, &y)) bot_item_to_grid(c.v["gem"], x, y, kPageBackpack);
                     }
                     if (c.t < 20) return TASK_RUN;
                     check(c, "0x18 the flawed amethyst is in the backpack", page(c, "gem", kPageBackpack));
                     return TASK_NEXT;
                 }});
    s.push_back(act("0x4F close the cube", [](Ctx&) { bot_click_button(BOT_BUTTON_CUBE_CLOSE, 0); }, 6));
    // Stash: open it (0x13 on the stash object), deposit, withdraw, store the cube.
    s.push_back(teleportNear("teleport next to the stash", objectAt(kObjStash, "stash"), 3));
    s.push_back(act("0x13 open the stash", [](Ctx& c) { bot_interact(BOT_UNIT_OBJECT, c.v["stash"]); }, 12));
    s.push_back(setGold(1000));
    s.push_back(act("0x4F deposit 600 gold", [](Ctx& c) {
        c.v["bank"] = (uint32_t)stats(c).goldBank;
        bot_click_button(BOT_BUTTON_STASH_DEPOSIT, 600);
    }, 1));
    s.push_back(until("0x4F the stash holds 600 more gold", [](Ctx& c) { return stats(c).goldBank == (int)c.v["bank"] + 600; }, kTicksPerSecond * 3));
    s.push_back(act("0x4F withdraw 200 gold", [](Ctx&) { bot_click_button(BOT_BUTTON_STASH_WITHDRAW, 200); }, 1));
    s.push_back(until("0x4F the stash gave 200 back", [](Ctx& c) { return stats(c).goldBank == (int)c.v["bank"] + 400 && stats(c).gold == 600; },
                      kTicksPerSecond * 3));
    toCursor(s, "cube");
    s.push_back(act("0x18 store the cube in the stash", [](Ctx& c) { bot_item_to_grid(c.v["cube"], 0, 0, kPageStash); }, 1));
    s.push_back(until("0x18 the cube is in the stash", [](Ctx& c) {
        BotItem it;
        return findItem(c, c.v["cube"], &it) && it.loc == BIL_STASH && it.page == kPageStash;
    }, kTicksPerSecond * 3));
    s.push_back(act("0x4F close the stash", [](Ctx&) { bot_click_button(BOT_BUTTON_STASH_CLOSE, 0); }, 6));
    // Socket: the flawed amethyst into the first socketed item the ground gives in a few tries (sockets are rolled).
    // Sockets roll with the item level, which follows the character's.
    s.push_back(act("raise the character to level 30", [](Ctx& c) { bot_set_stat(c.game, c.name, 12, 30); }, 4));
    s.push_back({"find a socketed item", [](Ctx& c) {
                     if (c.t % 12 != 0) return TASK_RUN;
                     static BotItem is[128];
                     const int n = bot_items(c.game, c.name, is, 128);
                     for (int i = 0; i < n; i++)
                         if (is[i].sockets > 0 && is[i].loc == BIL_INVENTORY) {
                             c.v["base"] = is[i].id;
                             return TASK_NEXT;
                         }
                     if (c.t > 12 * 8) return TASK_NEXT;
                     // A Spiked Club ("spc") often rolls sockets at normal quality; pick it up and look again.
                     const uint32_t g = bot_drop_item_code(c.game, c.name, "spc", 2);
                     if (g) bot_pickup_item(g);
                     return TASK_RUN;
                 }});
    toCursor(s, "gem");
    s.push_back(act("0x28 socket the flawed amethyst", [](Ctx& c) { if (c.v["base"]) bot_socket_item(c.v["gem"], c.v["base"]); }, 1));
    s.push_back(until("0x28 the item holds the gem", [](Ctx& c) {
        if (!c.v["base"]) return false;
        BotItemExtra ex[128];
        const int n = bot_item_extras(c.game, c.name, ex, 128);
        for (int i = 0; i < n; i++)
            if (ex[i].id == c.v["base"]) return ex[i].filled > 0 && strcmp(ex[i].gems[0], "gfv") == 0;
        return false;
    }, kTicksPerSecond * 3));
    return scenario_main("cube_stash: 0x20 0x2A 0x18 0x4F 0x28", s);
}
