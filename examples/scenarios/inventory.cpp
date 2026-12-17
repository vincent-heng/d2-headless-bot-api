// Scenario "inventory": the cursor, the backpack grid and the body slots: pick up to the cursor, drop, put into the
// grid, take out, swap the cursor with a grid item, equip, unequip, swap a worn item, the two-hand packets, the weapon
// set switch, stack two key stacks, drop gold, and the transmogrify hook. In the Rogue Encampment.
// Packets: 0x16 (both modes) 0x17 0x18 0x19 0x1A 0x1B 0x1C 0x1D 0x1E 0x1F 0x21 0x50 0x60 0x4C.
#include "common.h"

namespace {
bool onCursor(Ctx& c, const char* key) {
    BotItem it;
    return cursorItem(c, &it) && it.id == c.v[key];
}
bool equippedAt(Ctx& c, const char* key, int bodyLoc) {
    BotItem it;
    return findItem(c, c.v[key], &it) && it.loc == BIL_EQUIPPED && it.bodyLoc == bodyLoc;
}
bool inBackpack(Ctx& c, const char* key) {
    BotItem it;
    return findItem(c, c.v[key], &it) && it.loc == BIL_INVENTORY;
}
// GUID of the item worn at bodyLoc, 0 if none.
uint32_t wornAt(Ctx& c, int bodyLoc) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    for (int i = 0; i < n; i++)
        if (is[i].loc == BIL_EQUIPPED && is[i].bodyLoc == bodyLoc) return is[i].id;
    return 0;
}
// Puts whatever is on the cursor into a free backpack cell (0x18), and waits until the cursor is empty.
Task cursorToGrid() {
    return {"0x18 cursor item into the backpack", [](Ctx& c) {
                BotItem it;
                if (!cursorItem(c, &it)) return TASK_NEXT;
                int x = 0, y = 0;
                if (c.t % 10 == 0 && freeBackpackCell(c, it.w, it.h, &x, &y)) bot_item_to_grid(it.id, x, y, kPageBackpack);
                if (c.t < kTicksPerSecond * 3) return TASK_RUN;
                check(c, "0x18 the cursor item went into the backpack", false);
                return TASK_FAIL;
            }};
}
// Wears the item c.v[key] at bodyLoc again (0x19 from the backpack, 0x1A), if it is not worn there; skipped when the
// character had no such item.
Task wearAgain(const char* key, int bodyLoc) {
    return {std::string("wear ") + key + " again", [key, bodyLoc](Ctx& c) {
                if (!c.v[key] || equippedAt(c, key, bodyLoc)) return TASK_NEXT;
                if (c.t % 12 == 0) {
                    if (onCursor(c, key)) bot_equip(c.v[key], bodyLoc);
                    else bot_item_to_cursor(c.v[key]);
                }
                if (c.t < kTicksPerSecond * 4) return TASK_RUN;
                check(c, std::string(key) + " worn again", false);
                return TASK_FAIL;
            }};
}
// Puts the cursor item c.v[key] (w x h cells) into a free backpack cell.
Task toGrid(const char* key, int w, int h) {
    return {std::string("0x18 put ") + key + " into the backpack", [key, w, h](Ctx& c) {
                int x = 0, y = 0;
                if (c.t == 0) {
                    if (!freeBackpackCell(c, w, h, &x, &y)) return TASK_FAIL;
                    bot_item_to_grid(c.v[key], x, y, kPageBackpack);
                }
                if (inBackpack(c, key)) {
                    check(c, std::string("0x18 ") + key + " is in the backpack", true);
                    return TASK_NEXT;
                }
                if (c.t < kTicksPerSecond * 3) return TASK_RUN;
                check(c, std::string("0x18 ") + key + " is in the backpack", false);
                return TASK_FAIL;
            }};
}
}  // namespace

int main() {
    Scenario s;
    // Cursor and grid with a Hand Axe.
    s.push_back(dropCode("hax", 2, "axe"));
    s.push_back(pickUp("axe", true));
    s.push_back(act("0x17 drop the cursor item", [](Ctx& c) { bot_drop_cursor_item(c.v["axe"]); }, 1));
    s.push_back(until("0x17 the axe is on the ground", [](Ctx& c) {
        BotGroundItem g;
        return findGround(c, c.v["axe"], &g);
    }, kTicksPerSecond * 3));
    s.push_back(pickUp("axe", false));
    s.push_back(act("0x19 take the axe to the cursor", [](Ctx& c) { bot_item_to_cursor(c.v["axe"]); }, 1));
    s.push_back(until("0x19 the axe is on the cursor", [](Ctx& c) { return onCursor(c, "axe"); }, kTicksPerSecond * 3));
    s.push_back(toGrid("axe", 1, 3));
    // 0x1F: a second Hand Axe on the cursor goes into the first axe's cells, the first axe comes to the cursor.
    s.push_back(dropCode("hax", 2, "axe2"));
    s.push_back(pickUp("axe2", true));
    s.push_back(act("0x1F swap the cursor axe with the axe in the grid", [](Ctx& c) {
        BotItem it;
        if (findItem(c, c.v["axe"], &it)) bot_swap_cursor_grid(c.v["axe2"], c.v["axe"], it.x, it.y);
    }, 1));
    s.push_back(until("0x1F the first axe is on the cursor, the second in the grid", [](Ctx& c) { return onCursor(c, "axe") && inBackpack(c, "axe2"); },
                      kTicksPerSecond * 3));
    s.push_back(act("0x17 drop the first axe", [](Ctx& c) { bot_drop_cursor_item(c.v["axe"]); }, 8));
    s.push_back(dropCode("cap", 2, "cap"));
    s.push_back(pickUp("cap", true));
    // Body slots with the Cap and a Skull Cap ("skp").
    s.push_back(act("0x1A equip the cap", [](Ctx& c) { bot_equip(c.v["cap"], kBodyHead); }, 1));
    s.push_back(until("0x1A the cap is worn", [](Ctx& c) { return equippedAt(c, "cap", kBodyHead); }, kTicksPerSecond * 3));
    s.push_back(dropCode("skp", 2, "skull"));
    s.push_back(pickUp("skull", true));
    s.push_back(act("0x1D swap the skull cap with the worn cap", [](Ctx& c) { bot_swap_equipped(c.v["skull"], kBodyHead); }, 1));
    s.push_back(until("0x1D the skull cap is worn, the cap on the cursor", [](Ctx& c) { return equippedAt(c, "skull", kBodyHead) && onCursor(c, "cap"); },
                      kTicksPerSecond * 3));
    s.push_back(toGrid("cap", 2, 2));
    s.push_back(act("0x1C take the worn skull cap to the cursor", [](Ctx&) { bot_unequip(kBodyHead); }, 1));
    s.push_back(until("0x1C the skull cap is on the cursor", [](Ctx& c) { return onCursor(c, "skull"); }, kTicksPerSecond * 3));
    s.push_back(toGrid("skull", 2, 2));
    // Hands, with the start weapon (right hand) and shield (left hand) and a two-handed Short Staff ("sst", no
    // requirement). 0x1C and 0x1A: the weapon to the cursor and back.
    s.push_back(act("0x1C take the right-hand weapon to the cursor", [](Ctx& c) {
        c.v["weapon"] = wornAt(c, kBodyRightArm);
        c.v["shield"] = wornAt(c, kBodyLeftArm);
        bot_unequip(kBodyRightArm);
    }, 1));
    s.push_back(until("0x1C the weapon is on the cursor", [](Ctx& c) { return c.v["weapon"] && onCursor(c, "weapon"); }, kTicksPerSecond * 3));
    s.push_back(act("0x1A equip the weapon again", [](Ctx& c) { bot_equip(c.v["weapon"], kBodyRightArm); }, 1));
    s.push_back(until("0x1A the weapon is back in the right hand", [](Ctx& c) { return equippedAt(c, "weapon", kBodyRightArm); }, kTicksPerSecond * 3));
    // 0x1E: with both hands full, the two-handed staff goes into the right hand; the engine moves the hand items off.
    s.push_back(dropCode("sst", 2, "staff"));
    s.push_back(pickUp("staff", true));
    s.push_back(act("0x1E put the staff into the full hands", [](Ctx& c) { bot_double_swap_equipped(c.v["staff"], kBodyRightArm); }, 1));
    s.push_back(until("0x1E the staff is worn", [](Ctx& c) { return equippedAt(c, "staff", kBodyRightArm) || equippedAt(c, "staff", kBodyLeftArm); },
                      kTicksPerSecond * 3, false));
    s.push_back(cursorToGrid());
    // Back to weapon and shield, then 0x1B: the right hand empty, the shield in the left, the staff from the cursor
    // goes into the right hand and the shield comes off.
    s.push_back(act("0x1C take the staff off", [](Ctx& c) {
        if (wornAt(c, kBodyRightArm) == c.v["staff"]) bot_unequip(kBodyRightArm);
        else if (wornAt(c, kBodyLeftArm) == c.v["staff"]) bot_unequip(kBodyLeftArm);
    }, 10));
    s.push_back(cursorToGrid());
    s.push_back(wearAgain("weapon", kBodyRightArm));
    s.push_back(wearAgain("shield", kBodyLeftArm));
    s.push_back(act("0x1C take the weapon off again", [](Ctx&) { bot_unequip(kBodyRightArm); }, 10));
    s.push_back(cursorToGrid());
    s.push_back(act("0x19 take the staff to the cursor", [](Ctx& c) { bot_item_to_cursor(c.v["staff"]); }, 10));
    s.push_back(act("0x1B put the staff into the right hand, the shield coming off", [](Ctx& c) {
        bot_equip_remove_opposite(c.v["staff"], kBodyRightArm);
    }, 1));
    s.push_back(until("0x1B the staff is worn", [](Ctx& c) { return equippedAt(c, "staff", kBodyRightArm); }, kTicksPerSecond * 3, false));
    s.push_back(cursorToGrid());
    s.push_back(act("0x1C take the staff off", [](Ctx& c) {
        if (wornAt(c, kBodyRightArm) == c.v["staff"]) bot_unequip(kBodyRightArm);
    }, 10));
    s.push_back(cursorToGrid());
    s.push_back(wearAgain("weapon", kBodyRightArm));
    s.push_back(wearAgain("shield", kBodyLeftArm));
    // Weapon sets (expansion): the right hand of the other set is empty.
    s.push_back(act("0x60 switch to the second weapon set", [](Ctx& c) {
        static BotItem is[128];
        const int n = bot_items(c.game, c.name, is, 128);
        c.v["hand"] = 0;
        for (int i = 0; i < n; i++)
            if (is[i].loc == BIL_EQUIPPED && (is[i].bodyLoc == kBodyRightArm || is[i].bodyLoc == kBodyLeftArm)) c.v["hand"] = is[i].id;
        bot_weapon_swap();
    }, 1));
    s.push_back(until("0x60 the hands changed", [](Ctx& c) {
        static BotItem is[128];
        const int n = bot_items(c.game, c.name, is, 128);
        for (int i = 0; i < n; i++)
            if (is[i].id == c.v["hand"]) return is[i].loc != BIL_EQUIPPED || (is[i].bodyLoc != kBodyRightArm && is[i].bodyLoc != kBodyLeftArm);
        return true;
    }, kTicksPerSecond * 3, false));
    s.push_back(act("0x60 switch back", [](Ctx&) { bot_weapon_swap(); }, 10));
    // Stacks: two key stacks, one in the backpack and one on the cursor, merged by 0x21.
    s.push_back(dropCode("key", 2, "keys1"));
    s.push_back(pickUp("keys1", false));
    s.push_back(dropCode("key", 2, "keys2"));
    s.push_back(pickUp("keys2", true, false));
    s.push_back(act("0x21 stack the cursor keys onto the backpack keys", [](Ctx& c) {
        BotItem it;
        c.v["qty"] = findItem(c, c.v["keys1"], &it) ? (uint32_t)it.qty : 0;
        bot_stack_items(c.v["keys2"], c.v["keys1"]);
    }, 1));
    s.push_back(until("0x21 the backpack keys grew", [](Ctx& c) {
        BotItem it;
        return findItem(c, c.v["keys1"], &it) && it.qty > (int)c.v["qty"];
    }, kTicksPerSecond * 3, false));
    // Gold.
    s.push_back(setGold(1000));
    s.push_back(act("0x50 drop 100 gold", [](Ctx& c) { bot_drop_gold(c.me.uid, 100); }, 1));
    s.push_back(until("0x50 the gold went down by 100", [](Ctx& c) { return stats(c).gold == 900; }, kTicksPerSecond * 3));
    s.push_back(act("0x4C transmogrify hook with no item", [](Ctx&) { bot_transmogrify_item(0xFFFFFFFFu); }, 6));
    s.push_back(until("still in the game", [](Ctx& c) { BotSelf me; return bot_self(c.game, c.name, &me) == 1; }, 5));
    return scenario_main("inventory: 0x16 0x17 0x18 0x19 0x1A 0x1B 0x1C 0x1D 0x1E 0x1F 0x21 0x50 0x60 0x4C", s);
}
