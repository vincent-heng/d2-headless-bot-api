// Bot API: perception (in-process, engine structs) and actions (client packets).
// Perception and bot_spawn_monster must run on the server thread (call from on_tick).
// Offsets and packet formats are cited in API_NOTES.md.
#pragma once
#include <cstddef>
#include <cstdint>

struct BotSelf {
    uint32_t uid;
    int x, y;          // engine coordinates (D2Common::Units::GetCoords)
    int life, maxlife; // whole points (stat value >> 8)
    uint32_t xp;
    int level;
};

struct BotMonster {
    uint32_t id;       // unit GUID
    int type;          // monster class id (MonStats row)
    int x, y;
    int life;          // stat value >> 8 (shift under test, see API_NOTES.md); <= 0 when dead
    int lifeRaw;       // raw stat value
    int mode;          // anim mode (0 = death, 12 = dead)
    int maxlife;       // real max life, stat 7 (maxhp) >> 8, same shift as life
};

// ---- G0 extensions (all server thread, in-process; sources in API_NOTES.md) ----
struct BotStats {
    int mana, maxmana;        // whole points (stat >> 8, shift verified by value, see API_NOTES.md)
    int gold, goldBank;       // inventory gold, stash gold
    int statPoints, skillPoints;  // unspent
    int str, dex, vit, ene;   // base values (no item bonus)
    int minDurPct;            // lowest durability percent over equipped items with durability, 100 if none
};
enum BotItemKind { BIK_OTHER = 0, BIK_HEALTH, BIK_MANA, BIK_REJUV, BIK_TP_SCROLL, BIK_ID_SCROLL, BIK_TP_TOME, BIK_ID_TOME, BIK_BELT };
enum BotItemLoc { BIL_INVENTORY = 0, BIL_EQUIPPED = 1, BIL_BELT = 2, BIL_OTHER = 9 };
struct BotItem {
    uint32_t id;       // unit GUID
    char code[5];      // Misc/Weapons/Armor code, e.g. "hp1"
    int kind;          // BotItemKind
    int tier;          // potions: 1..5 (rejuv: rvs 1, rvl 2), else 0
    int loc;           // BotItemLoc (anim mode: 0 container, 1 equipped, 2 belt)
    int x, y;          // grid cell (inventory or belt page); belt column = x
    int bodyLoc;       // equipped: body location, else 0
    int qty;           // stat 70 (scrolls, tomes), 1 if none
    int durPct;        // 100 * dur / maxdur, -1 if the item has no durability
};
struct BotSkill { int id; int level; int bonus; };  // id = Skills.txt row, level = hard points, bonus = effective bonus from the engine (GetSkillBonus: items such as a start-skill staff, shrines, all-skills)
struct BotMonsterInfo {
    int alignment;          // MonStats Align (2 = friendly town NPC)
    int level;              // unit level stat
    int special;            // champion, unique or super unique
    int unique;             // unique or super unique
    int supportCaster;      // shaman list or Blood Raven class
    int neverCount, flying, npc;  // MonStats flags
    int physImmune;         // 1 if physical resist stat >= 100 (applies to Bash, Attack, Double Swing)
    int classId;
};

// Perception. Return 1 on success (bot_monsters: number of monsters written, 0 allowed, -1 on error).
extern "C" int bot_self(const char* gameName, const char* charName, BotSelf* out);
extern "C" int bot_monsters(const char* gameName, const char* charName, int maxDist, BotMonster* out, int cap);
// Test helper: spawn a monster of class classId next to the player. Returns its GUID or 0.
extern "C" uint32_t bot_spawn_monster(const char* gameName, const char* charName, int classId, int dx, int dy);

extern "C" int bot_stats(const char* gameName, const char* charName, BotStats* out);
extern "C" int bot_items(const char* gameName, const char* charName, BotItem* out, int cap);   // returns count, -1 on error
extern "C" int bot_skills(const char* gameName, const char* charName, BotSkill* out, int cap); // returns count, -1 on error
extern "C" int bot_monster_info(const char* gameName, const char* charName, uint32_t guid, BotMonsterInfo* out);
extern "C" void bot_dump_g0(const char* gameName, const char* charName);  // prints every G0 read to stderr

extern "C" int bot_level_id(const char* gameName, const char* charName);  // eD2LevelId, 1 = Rogue Encampment, 2 = Blood Moor
extern "C" int bot_skill_town(int skill);                                // Skills.txt town column (1 = usable in town)
extern "C" void bot_dump_levels(const char* gameName, const char* charName);
extern "C" int bot_level_point(const char* gameName, const char* charName, int levelId, int which, int* x, int* y);  // which 0 = centre, 1 = first warp
// All warp points of a level (same coordinates as which = 1). Writes up to cap points; returns the level's warp count (may exceed cap), -1 if the level is not found.
extern "C" int bot_level_warps(const char* gameName, const char* charName, int levelId, int* xs, int* ys, int cap);

// Actions: build the client packet and hand it to the sender installed by the host.
typedef void (*BotSendFn)(const uint8_t* data, size_t n);
void bot_set_sender(BotSendFn fn);
void bot_move_to(int x, int y);                // 0x03 run to location
void bot_attack_unit(uint32_t monsterGuid);    // 0x06 left skill on entity (type 1 = monster)
void bot_use_potion(uint32_t itemGuid);        // 0x26 use item at player coords (potion from belt/inventory); 0x20 is for scrolls and books and needs x,y

// Collision around (x0,y0), w*h cells: 0 unknown, 1 blocked, 2 free (only rooms near the player are loaded).
extern "C" int bot_collision(const char* gameName, const char* charName, int x0, int y0, int w, int h, uint8_t* out);
// Forces the map seed of games created afterwards (Server.cpp:434 GAME_SetForcedGameSeed). Call from the server thread.
extern "C" void bot_set_seed(uint32_t seed);
extern "C" int bot_game_seed(const char* gameName, uint32_t* low, uint32_t* high);
extern "C" int bot_monster_hp_range(int classId, int* lo, int* hi);  // MonStats.txt HP, Normal

// ---- G2 extension: objects (portals) and own anim mode. Server thread, in-process. ----
struct BotObject { uint32_t id; int classId; int x, y; int mode; };
// Objects (unit type 2) in the rooms around the player within maxDist. Returns the count, -1 on error.
extern "C" int bot_objects(const char* gameName, const char* charName, int maxDist, BotObject* out, int cap);
// Own anim mode (eD2PlayerMode: 0 death, 1 neutral, 2 walk, 3 run, 4 get hit, 5 town neutral, 6 town walk, 7 attack1, ...). -1 on error.
extern "C" int bot_self_mode(const char* gameName, const char* charName);

// ---- Faster than real time (server thread only, call from on_tick; recipe in docs/SPEED.md) ----
extern "C" void bot_set_frame_rate(int fps);              // engine frame rate, default 25; the period is 1000/fps whole ms
extern "C" int bot_game_frame(const char* gameName);      // frame counter of the game, -1 if not found
extern "C" void bot_pump_pass(void);                      // network in, one game frame if due, network out
