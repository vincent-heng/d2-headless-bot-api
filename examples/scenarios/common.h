// Values and small tasks the scenario bots share. Class ids are MonStats.txt and Objects.txt rows of Act 1.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "scenario.h"

enum {
    kTown = 1, kBloodMoor = 2, kColdPlains = 3,
    kGheed = 147, kAkara = 148, kKashya = 150, kCharsi = 154, kWarriv = 155,
    kFallen = 19,
    kObjTownPortal = 59, kObjStash = 267,
    kBodyHead = 1, kBodyRightArm = 4, kBodyLeftArm = 5,
    kPageBackpack = 0, kPageCube = 3, kPageStash = 4,
    kMenuTrade = 1, kMenuGamble = 2, kMenuHire = 3,
};

inline bool isWaypointClass(int c) {
    static const int k[] = {119, 145, 156, 157, 237, 238, 288, 323, 324, 398, 402, 429, 494, 496, 511, 539};
    for (int w : k)
        if (w == c) return true;
    return false;
}

inline long dist2(int ax, int ay, int bx, int by) { return (long)(ax - bx) * (ax - bx) + (long)(ay - by) * (ay - by); }

// Finder for teleportNear: a monster (town NPC) of the class, its GUID kept in c.v[key].
inline std::function<bool(Ctx&, int*, int*)> npcAt(int classId, const char* key) {
    return [classId, key](Ctx& c, int* x, int* y) {
        BotMonster m;
        if (!findMonster(c, classId, &m)) return false;
        c.v[key] = m.id;
        *x = m.x;
        *y = m.y;
        return true;
    };
}
inline std::function<bool(Ctx&, int*, int*)> objectAt(int classId, const char* key) {
    return [classId, key](Ctx& c, int* x, int* y) {
        BotObject o;
        if (!findObject(c, classId, &o)) return false;
        c.v[key] = o.id;
        *x = o.x;
        *y = o.y;
        return true;
    };
}

// Opens an NPC's menu the way the client does: 0x13 interact, 0x2F start the dialogue, 0x38 the menu entry.
// The trade and gamble menus fill the store (bot_store_items, bot_gamble_items), the hire menu the offers.
inline void openNpc(Scenario& s, const char* key, int menu) {
    s.push_back(act("0x13 interact with the NPC", [key](Ctx& c) { bot_interact(BOT_UNIT_MONSTER, c.v[key]); }, 6));
    s.push_back(act("0x2F open the NPC dialogue", [key](Ctx& c) { bot_npc_open(c.v[key]); }, 6));
    if (menu) s.push_back(act("0x38 choose the menu entry", [key, menu](Ctx& c) { bot_npc_menu(c.v[key], menu, 0); }, 10));
}

// Drops an item of the code at the player's feet; its GUID goes to c.v[key]. Hard check.
inline Task dropCode(const char* code, int quality, const char* key) {
    return {std::string("drop a ") + code, [code, quality, key](Ctx& c) {
                const uint32_t g = bot_drop_item_code(c.game, c.name, code, quality);
                check(c, std::string("item ") + code + " dropped", g != 0);
                if (!g) return TASK_FAIL;
                c.v[key] = g;
                return TASK_NEXT;
            }};
}

// Picks the item c.v[key] up into the bags (0x16 param 0) or onto the cursor (param 1) and waits for it.
inline Task pickUp(const char* key, bool toCursor, bool hard = true) {
    return {std::string("0x16 pick up ") + key + (toCursor ? " to the cursor" : ""), [key, toCursor, hard](Ctx& c) {
                if (c.t == 0) toCursor ? bot_pickup_item_to_cursor(c.v[key]) : bot_pickup_item(c.v[key]);
                BotItem it;
                if (findItem(c, c.v[key], &it) && (toCursor ? it.loc == BIL_CURSOR : it.loc != BIL_CURSOR)) {
                    check(c, std::string("picked up ") + key, true, hard);
                    return TASK_NEXT;
                }
                if (c.t < kTicksPerSecond * 4) return TASK_RUN;
                check(c, std::string("picked up ") + key, false, hard);
                return hard ? TASK_FAIL : TASK_NEXT;
            }};
}

inline Task warpTo(int levelId) {
    return {"go to level " + std::to_string(levelId), [levelId](Ctx& c) {
                if (c.t == 0) bot_warp_to_level(c.game, c.name, levelId);
                if (bot_level_id(c.game, c.name) == levelId && c.t > 10) return TASK_NEXT;
                if (c.t > kTicksPerSecond * 5) {
                    check(c, "reached level " + std::to_string(levelId), false);
                    return TASK_FAIL;
                }
                return TASK_RUN;
            }};
}

inline Task setGold(int gold) {
    return act("set gold to " + std::to_string(gold), [gold](Ctx& c) { bot_set_gold(c.game, c.name, gold); }, 4);
}

// A free backpack cell for an item of w x h cells (the 10 x 4 grid of the expansion), or false.
inline bool freeBackpackCell(Ctx& c, int w, int h, int* fx, int* fy) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    bool used[4][10] = {};
    for (int i = 0; i < n; i++)
        if (is[i].loc == BIL_INVENTORY && is[i].page == kPageBackpack)
            for (int dy = 0; dy < is[i].h; dy++)
                for (int dx = 0; dx < is[i].w; dx++)
                    if (is[i].y + dy < 4 && is[i].x + dx < 10) used[is[i].y + dy][is[i].x + dx] = true;
    for (int y = 0; y + h <= 4; y++)
        for (int x = 0; x + w <= 10; x++) {
            bool ok = true;
            for (int dy = 0; dy < h && ok; dy++)
                for (int dx = 0; dx < w && ok; dx++) ok = !used[y + dy][x + dx];
            if (ok) {
                *fx = x;
                *fy = y;
                return true;
            }
        }
    return false;
}
