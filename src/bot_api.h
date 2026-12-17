/* d2-headless-bot-api: state reads from the engine and actions sent as client packets.
 *
 * Threading: every function that takes a game name reads engine structs and must run on the
 * server thread, that is from inside the host's on_tick callback. The action functions only build
 * a packet and pass it to the sender installed with bot_set_sender; they can run anywhere the
 * sender can.
 *
 * Return values, the same rule everywhere:
 *   - Functions that fill one struct or a few out-parameters return 1 on success and 0 when the
 *     game, the player or the requested thing is not found, or an argument is invalid.
 *   - Functions that fill an array return the number of entries written (0..cap) and -1 when the
 *     game or the player is not found, or an argument is invalid. Entries beyond cap are dropped.
 *   - Functions that return one value return it (always >= 0) and -1 when it cannot be read.
 *   - Actions return 1 when the packet was handed to the sender and 0 when no sender is installed.
 * Out-pointers must not be NULL (a NULL out-pointer is treated as an invalid argument).
 *
 * Units: positions are engine coordinates (D2Common GetCoords, the unit of bot_collision). Life
 * and mana are whole points.
 *
 * Every engine field and packet layout is cited in docs/API_NOTES.md, with a status saying whether
 * it was verified in a run or only read from the engine source. */
#ifndef D2_HEADLESS_BOT_API_H
#define D2_HEADLESS_BOT_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Why a read returned nothing ----------------------------------------------------------- */

/* Set by every read that looks up the game and the player (server thread only, like the reads): read it
 * right after a call that returned 0, -1 or an empty list. */
typedef enum BotStatus {
    BOT_OK = 0,
    BOT_NO_GAME,    /* no game with that name (not created yet, or closed) */
    BOT_GAME_BUSY,  /* the game exists but could not be locked */
    BOT_NO_PLAYER,  /* the game has no client with that character name (not joined yet) */
    BOT_NO_DATA     /* the player exists but the requested data is missing (no room, no level, ...) */
} BotStatus;
BotStatus bot_last_error(void);
const char* bot_status_name(BotStatus s); /* "ok", "no game", "game busy", "no player", "no data" */

/* ---- Self ---------------------------------------------------------------------------------- */

typedef struct BotSelf {
    uint32_t uid;       /* unit GUID */
    int x, y;           /* engine coordinates */
    int life, maxlife;  /* whole points */
    uint32_t xp;
    int level;
} BotSelf;

typedef struct BotStats {
    int mana, maxmana;           /* whole points */
    int gold, goldBank;          /* inventory gold, stash gold */
    int statPoints, skillPoints; /* unspent */
    int str, dex, vit, ene;      /* base values, without item bonuses */
    int minDurPct;               /* lowest durability percent of the equipped items, 100 if none has durability */
    int repairCost;              /* gold a repair-all of the equipped items would cost now (Charsi prices), 0 when nothing needs repair */
} BotStats;

int bot_self(const char* gameName, const char* charName, BotSelf* out);
int bot_stats(const char* gameName, const char* charName, BotStats* out);
/* Own animation mode (player modes: 0 death, 1 neutral, 2 walk, 3 run, 4 get hit, 5 town neutral,
 * 6 town walk, 7 attack 1, 8 attack 2, ...). */
int bot_self_mode(const char* gameName, const char* charName);

/* ---- Monsters ------------------------------------------------------------------------------ */

typedef struct BotMonster {
    uint32_t id;  /* unit GUID */
    int type;     /* monster class id (MonStats.txt row) */
    int x, y;
    int life;     /* whole points, <= 0 when dead */
    int lifeRaw;  /* raw stat value (life << 8) */
    int mode;     /* animation mode: 0 death, 12 dead */
    int maxlife;  /* whole points */
    int typeFlags;    /* monster type word: champion 0x04, unique 0x08, minion 0x10, ghostly 0x40 (MONTYPE_*) */
    uint64_t umods;   /* bit n set when the monster has modifier n (MonUMod.txt row: enchants) */
    int res[6];       /* resist stats: physical 36, magic 37, fire 39, lightning 41, cold 43, poison 45; 100 or more = immune */
} BotMonster;

typedef struct BotMonsterInfo {
    int classId;
    int alignment;     /* MonStats.txt Align: 0 for hostile monsters; town NPCs read 1 (see docs/API_NOTES.md) */
    int level;         /* unit level stat */
    int special;       /* 1 for a champion, unique or super unique monster */
    int unique;        /* 1 for a unique or super unique monster */
    int supportCaster; /* 1 for the shaman classes (Fallen Shaman and its variants); Blood Raven is not included */
    int neverCount, flying, npc; /* MonStats.txt flags */
    int physImmune;    /* 1 if the physical resist stat is >= 100 */
    int res[6];        /* as BotMonster.res */
} BotMonsterInfo;

/* Monsters (unit type 1) in the rooms loaded around the player, within maxDist. Town NPCs are
 * monsters too: check bot_monster_info().npc before attacking. */
int bot_monsters(const char* gameName, const char* charName, int maxDist, BotMonster* out, int cap);
/* Details of one monster near the player, by GUID. */
int bot_monster_info(const char* gameName, const char* charName, uint32_t guid, BotMonsterInfo* out);
/* MonStats.txt hit points of a class, Normal difficulty: the raw table values, which the engine
 * scales by the monster level when the monster spawns (use BotMonster.maxlife for a monster's real
 * life). Needs the game data loaded, that is a created server. */
int bot_monster_hp_range(int classId, int* low, int* high);
/* Display name of a monster class or a level, from the game's own string tables, as UTF-8.
 * Return 1 and a NUL-terminated name (truncated to cap - 1 bytes), 0 for an unknown id. */
int bot_monster_name(int classId, char* out, int cap);
int bot_level_name(int levelId, char* out, int cap);
/* Any locale string by id (a mercenary's BotMerc.nameId, for one). Same return as bot_monster_name. */
int bot_string(int stringId, char* out, int cap);
/* ---- Items and skills ---------------------------------------------------------------------- */

typedef enum BotItemKind {
    BIK_OTHER = 0, BIK_HEALTH, BIK_MANA, BIK_REJUV, BIK_TP_SCROLL, BIK_ID_SCROLL, BIK_TP_TOME, BIK_ID_TOME, BIK_BELT
} BotItemKind;
typedef enum BotItemLoc { BIL_INVENTORY = 0, BIL_EQUIPPED = 1, BIL_BELT = 2, BIL_CURSOR = 4, BIL_STASH = 7, BIL_OTHER = 9 } BotItemLoc;

/* Magic properties of an item, whole engine values. Stat ids: 127 all skills, 83 class skills, 188 skill tab, 105 fcr, 93 ias,
 * 96 frw, 99 fhr, 102 fbr, 7 life, 9 mana, 39 fire, 43 cold, 41 lightning, 45 poison resist, 80 mf, 79 gold find, 0..3 str ene dex vit,
 * 60 life leech, 62 mana leech, 136 crushing blow, 141 deadly strike, 20 to block, 107 single skill (layer = skill id). */
#define BOT_AFFIX_SKILLS 6
typedef struct BotAffix {
    int allSkills, classSkills, tabSkills, fcr, ias, frw, fhr, fbr, life, mana;
    int resFire, resCold, resLight, resPois, mf, gf, str, dex, vit, ene;
    int lifeLeech, manaLeech, crushing, deadly, block;
    int nSkills;                         /* +N to one skill of the player's class (stat 107), at most BOT_AFFIX_SKILLS */
    int skillId[BOT_AFFIX_SKILLS], skillLvl[BOT_AFFIX_SKILLS];
} BotAffix;

typedef struct BotItem {
    uint32_t id;   /* unit GUID */
    char code[5];  /* item code, NUL-terminated, e.g. "hp1" */
    int kind;      /* BotItemKind */
    int tier;      /* potions: 1..5 (rejuvenation: 1 small, 2 full), else 0 */
    int loc;       /* BotItemLoc */
    int x, y;      /* grid cell in the inventory, or in the belt (belt column = x) */
    int bodyLoc;   /* equipped items: body location, else 0 */
    int qty;       /* quantity stat (scrolls, tomes; 0 for an empty tome), 1 when the item has none */
    int durPct;    /* 100 * durability / max durability, -1 if the item has no durability */
    int quality;   /* 1 low, 2 normal, 3 superior, 4 magic, 5 set, 6 rare, 7 unique, 8 crafted (ItemQuality), 0 if unknown */
    char name[64]; /* name as the game shows it, UTF-8: base item, with the magic affixes, the rare name, or the unique or
                      set name; "" if the tables are not loaded. Read from the game's own data files at run time */
    /* Equipment reads (zero for items that do not go to a body slot or have no such stat) */
    int slot;          /* body location the item goes to, 0 if none (potions, scrolls, charms); weapons 4, shields 5, rings 6 */
    int w, h;          /* inventory size in cells */
    int twoHanded;     /* 1 if two-handed */
    int minDmg, maxDmg; /* weapon damage as held */
    int edPct;         /* enhanced damage percent (stat 17) */
    int defence;       /* armour class (stat 31) */
    int reqStr, reqDex, reqLvl; /* requirements */
    int reqOk;         /* 1 if this character meets the requirements (engine check) */
    int identified, ethereal, runeword, sockets; /* item flags, socket count (stat 194) */
    int mercOk;        /* 1 if the hired mercenary could wear it */
    BotAffix af;       /* magic properties */
    int unid;          /* 1 if the item is not identified */
    int page;          /* inventory page of a stored item: 0 backpack, 3 cube, 4 stash */
    int sellValue;     /* gold a vendor pays now (backpack and stash items, 0 for potions and scrolls) */
    int socketed, starter; /* item flags: has sockets, start item */
} BotItem;

typedef struct BotSkill {
    int id;     /* Skills.txt row */
    int level;  /* hard points */
    int bonus;  /* effective bonus computed by the engine (items, shrines, +all skills) */
    int weaponBlocked; /* 1 if the equipped weapons do not allow it now (engine CanUseSkill code 2: a bow skill with a javelin,
                          no quantity left), else 0 */
} BotSkill;

int bot_items(const char* gameName, const char* charName, BotItem* out, int cap);
int bot_skills(const char* gameName, const char* charName, BotSkill* out, int cap);
/* SkillDesc.txt layout of a skill (the in-game skill tree): tab 1..3 (0 = not on a tree), row 1..6, column 1..3, and the name
 * from the string table (strName). Static data, no game needed. 1, 0 for an id without a SkillDesc line. */
typedef struct BotSkillDesc {
    int page, row, col;
    char name[48];
} BotSkillDesc;
int bot_skill_desc(int skillId, BotSkillDesc* out);
/* Skills.txt "town" column of a skill: 1 if it can be used in town, 0 if not. */
int bot_skill_town(int skillId);
/* 1 if the skill would pass the engine's weapon type test (Skills.txt itypea/b, etypea/b, both hands) with this item in the
 * weapon hand and the left-hand item kept; 0 if not, -1 if the item or skill is unknown. The item may be anywhere the player
 * holds it. Ammunition is not checked. */
int bot_item_skill_fit(const char* gameName, const char* charName, uint32_t itemId, int skillId);
/* Kind and tier of an item code (pure function, no engine access). Returns the BotItemKind and
 * writes the tier to *tier when tier is not NULL. */
int bot_item_kind(const char* code, int* tier);

/* Items lying on the ground (unit type 4, mode 3) in the rooms loaded around the player, within maxDist. */
typedef struct BotGroundItem {
    uint32_t id;   /* unit GUID */
    char code[5];  /* item code, NUL-terminated */
    int quality;   /* as BotItem.quality */
    int x, y;      /* engine coordinates */
    int qty;       /* gold piles: the amount of gold, else 1 */
    char name[64]; /* as BotItem.name */
    int kind, tier;   /* as BotItem.kind and BotItem.tier */
    int amount;       /* gold piles: the gold amount, else 0 */
    int w, h;         /* inventory size in cells */
    BotItem gear;     /* equipment reads of the item (BotItem equipment fields), for items that are not gold, potions or scrolls */
} BotGroundItem;
int bot_ground_items(const char* gameName, const char* charName, int maxDist, BotGroundItem* out, int cap);

/* ---- Level and map ------------------------------------------------------------------------- */

/* Level id of the player's room: 1 Rogue Encampment, 2 Blood Moor, ... */
int bot_level_id(const char* gameName, const char* charName);

/* Points of a level for bot_level_point. Corners are inset by 8 tiles from the level rectangle. */
typedef enum BotLevelPoint {
    BOT_POINT_CENTRE = 0,
    BOT_POINT_FIRST_WARP = 1,
    BOT_POINT_CORNER_MIN_X_MIN_Y = 2,
    BOT_POINT_CORNER_MAX_X_MIN_Y = 3,
    BOT_POINT_CORNER_MIN_X_MAX_Y = 4,
    BOT_POINT_CORNER_MAX_X_MAX_Y = 5
} BotLevelPoint;

/* A point of a level loaded next to the player's level (the player's own level and the ones
 * chained to it). `which` is a BotLevelPoint; any other value returns 0. */
int bot_level_point(const char* gameName, const char* charName, int levelId, int which, int* x, int* y);

/* Upper bound of the warp points a level can have (engine array size). */
#define BOT_MAX_WARPS 9
/* Warp points of a level, in the same coordinates as BOT_POINT_FIRST_WARP. */
int bot_level_warps(const char* gameName, const char* charName, int levelId, int* xs, int* ys, int cap);

/* Collision cells of the rectangle (x0, y0, w, h): out[j * w + i] is 0 when no loaded room covers
 * the cell (unknown), 1 when it is blocked for a player and 2 when it is free. Only rooms near the
 * player are loaded. w and h must be > 0. */
int bot_collision(const char* gameName, const char* charName, int x0, int y0, int w, int h, uint8_t* out);

/* ---- Objects ------------------------------------------------------------------------------- */

typedef struct BotObject {
    uint32_t id;  /* unit GUID */
    int classId;  /* Objects.txt row, e.g. 59 = Town Portal */
    int x, y;
    int mode;     /* animation mode */
} BotObject;

/* Objects (unit type 2) in the rooms loaded around the player, within maxDist. */
int bot_objects(const char* gameName, const char* charName, int maxDist, BotObject* out, int cap);

/* ---- Quests, waypoints, warps (server thread) ---------------------------------------------- */

/* Quest record bit of the player: questId eD2Quests (1 = Den of Evil), state eD2QuestState (0 Completed, 1 RewardAwaits,
 * 13 JustCompleted). Returns 0 or 1, -1 on error. */
int bot_quest_state(const char* gameName, const char* charName, int questId, int state);
/* Waypoint number (Levels.txt Waypoint column) activated for the player in the current difficulty: 0 or 1, -1 on error. */
int bot_waypoint_active(const char* gameName, const char* charName, int waypointNo);
/* Difficulty of the player's game: 0 Normal, 1 Nightmare, 2 Hell; -1 on error. */
int bot_difficulty(const char* gameName, const char* charName);
/* Raw resistances of the player (ItemStatCost rows 39 fire, 43 cold, 41 lightning, 45 poison), items included, without the
 * difficulty penalty (the game applies it in the damage formula). out[4] = {fire, cold, lightning, poison}. 1, 0 on error. */
int bot_self_resists(const char* gameName, const char* charName, int out[4]);
/* Player stat totals (GetUnitStat layer 0, the value the character screen reads, items included) for each eD2UnitStat id in
 * ids[0..n): out[i] gets the value of ids[i]. Returns n, 0 on error. */
int bot_self_stats(const char* gameName, const char* charName, const int* ids, int n, int* out);
/* Warp units (unit type 5: tiles and stairs, the targets of packet 0x13) in the rooms around the player. */
int bot_warp_units(const char* gameName, const char* charName, int maxDist, BotObject* out, int cap);

/* ---- Town: vendors, gambling (server thread) ----------------------------------------------- */

/* One item an NPC offers. price = gold the server charges for one purchase (buy, or gamble for bot_gamble_items). */
typedef struct BotStoreItem { uint32_t id; char code[5]; int kind; int tier; int price; int qty; } BotStoreItem;
/* Items of the NPC whose trade window is open (filled after the trade menu, packet 0x38 action 1). Count, -1 if the NPC is not near. */
int bot_store_items(const char* gameName, const char* charName, uint32_t npcGuid, BotStoreItem* out, int cap);
/* GUID of the NPC the player is interacting with (the server's own record, SUnit::GetInteractedNpc), 0 if none, -1 if not in game.
   Sales and repairs are refused unless it is the vendor named in the packet: the store list alone can be read before that. */
long long bot_interacted_npc(const char* gameName, const char* charName);
/* Items the gamble vendor offers this player after the gamble menu was opened. Count, -1 if the NPC is not near. */
int bot_gamble_items(const char* gameName, const char* charName, uint32_t npcGuid, BotStoreItem* out, int cap);

/* ---- Mercenary (server thread) ------------------------------------------------------------- */

typedef struct BotMerc {
    int has, alive;
    int mode;               /* animation mode (0 death, 1 neutral, 12 dead) */
    uint32_t id;            /* unit GUID */
    int classId;            /* MonStats row (Rogue Scout 271) */
    int level;
    int life, maxlife;      /* whole points; life is 0 when dead */
    int nameId;             /* name string id */
    int hirelingId;         /* Hireling.txt Id of its line */
    int reviveCost;         /* gold the revive packet would charge */
    int x, y;
} BotMerc;
/* The player's hired mercenary, alive or dead (has = 0 when none). Returns 1, -1 on error. */
int bot_merc(const char* gameName, const char* charName, BotMerc* out);
/* Items worn by the mercenary (loc = BIL_EQUIPPED). Count, 0 when no mercenary, -1 on error. */
int bot_merc_items(const char* gameName, const char* charName, BotItem* out, int cap);

typedef struct BotMercOffer {
    int nameId;             /* what packet 0x36 carries */
    int cost;               /* gold, rolled by the engine like the hire handler */
    int hirelingId, level, classId;
} BotMercOffer;
/* Mercenaries the NPC offers now (0 until its hire menu was opened). Count, -1 on error. */
int bot_merc_offers(const char* gameName, const char* charName, uint32_t npcGuid, BotMercOffer* out, int cap);

/* ---- Death (server thread) ----------------------------------------------------------------- */

typedef struct BotCorpse { uint32_t id; int x, y; } BotCorpse;
/* The player's own corpse after a death. 1 when one lies near the player, 0 when none, -1 on error. */
int bot_player_corpse(const char* gameName, const char* charName, BotCorpse* out);

/* ---- Crafting (server thread; the table reads need no game) -------------------------------- */

typedef struct BotItemExtra {
    uint32_t id;
    int page;            /* inventory page: 0 backpack, 3 cube, 4 stash, 255 not in a grid */
    int quality, ilvl;
    int sockets, filled; /* socket count, items socketed in it */
    int identified, ethereal, runeword;
    int rwIndex;         /* Runes.txt row of the runeword the item forms, -1 if none */
    int typeId;          /* ItemTypes row of the base */
    int ntypes;
    uint16_t types[24];  /* item types the base is equivalent to, among the types Runes.txt mentions */
    char gems[6][5];     /* codes of the socketed items in socket order */
} BotItemExtra;
/* Crafting facts for every item the player holds (backpack, stash, cube, equipped, cursor). Count, -1 on error. */
int bot_item_extras(const char* gameName, const char* charName, BotItemExtra* out, int cap);

typedef struct BotRuneword {
    int index;           /* Runes.txt row */
    char name[48];
    int complete, server;
    int nrunes;
    char runes[6][5];
    int nitypes, netypes;
    int itypes[6], etypes[3];
} BotRuneword;
/* Runes.txt rows. Count, -1 on error. */
int bot_runeword_defs(BotRuneword* out, int cap);

typedef struct BotCubeRecipe { int nin; char in[3][5]; int inQty[3]; char out[5]; int outQty; } BotCubeRecipe;
/* CubeMain.txt recipes whose inputs and first output are named items (rune and gem upgrades). Count, -1 on error. */
int bot_cube_recipes(BotCubeRecipe* out, int cap);

/* ---- Map seed ------------------------------------------------------------------------------ */

/* Forces the map seed of the games created afterwards. Call from the server thread. */
void bot_set_seed(uint32_t seed);
int bot_game_seed(const char* gameName, uint32_t* low, uint32_t* high);

/* ---- Actions (client packets) ---------------------------------------------------------------- */

/* The host installs the function that sends client packets to the server. */
typedef void (*BotSendFn)(const uint8_t* data, size_t size);
void bot_set_sender(BotSendFn fn);

int bot_move_to(int x, int y);               /* 0x03: run to a location */
int bot_attack_unit(uint32_t monsterGuid);   /* 0x06: left skill on a monster */
/* 0x26: drink a potion. Verified in a run for a belt potion (docs/API_NOTES.md). Scrolls and
 * tomes use packet 0x20, which needs the player's coordinates. */
int bot_use_potion(uint32_t itemGuid);
/* 0x16: pick up a ground item (bot_ground_items) into the inventory. The character walks to the item first,
 * so the item shows up in bot_items a few frames later, when the bags have room. */
int bot_pickup_item(uint32_t itemGuid);

/* ---- World changes (server thread; for mods, scenarios and tests) ---------------------------- */

/* These act on the engine directly, not through client packets: a real player cannot do any of them, so
 * use them to build a scenario or a mod, not to play. Run them from on_tick, like the reads. Each takes
 * the game and character names and follows the return rule above: 1 on success, 0 when the game, the
 * player or the target is not found, an argument is invalid or the engine refuses (nothing changed in
 * that case). The two spawn functions return the new unit's GUID instead, 0 on failure. */

#define BOT_ACTS 5
/* Act (1..5) of a level id, -1 for an id that is not a level of the game. Pure function, no engine access. */
int bot_level_act(int levelId);
/* 1 if the level is the town of its act (levels 1, 40, 75, 103 and 109). Pure function. */
int bot_level_is_town(int levelId);

/* Puts the player at engine coordinates (x, y) of the level it stands in, the way the Teleport skill does
 * (the engine's own relocation, without the skill's mana cost or the level's teleport rule). Fails when
 * the cell is blocked or in a room that is not loaded, so pick a cell from bot_collision. */
int bot_teleport(const char* gameName, const char* charName, int x, int y);
/* Moves the player to another level of its act, at the level's own entry point, as taking a waypoint does
 * (the waypoint does not need to be active). Fails when levelId is in another act: an act change needs the
 * client to reload the act, which a raw bot connection does not do. */
int bot_warp_to_level(const char* gameName, const char* charName, int levelId);

/* Objects.txt row of a chest the engine itself puts in the first act ("Chest" in the random chest table). */
#define BOT_OBJECT_CHEST 5
/* Spawns an object of Objects.txt row classId at (dx, dy) from the player and returns its GUID, 0 on
 * failure. Chests (BOT_OBJECT_CHEST) are the point of this call, but any plain object works. Rows 1..572 are
 * accepted; 573 and above are the engine's random-object generators and are refused. */
uint32_t bot_spawn_object(const char* gameName, const char* charName, int classId, int dx, int dy);
/* Unspawns an object or a monster by GUID, in the rooms loaded around the player: the unit disappears
 * without dying (no corpse, no experience, no drop) and connected clients are told to forget it. The engine
 * numbers units per type, so a monster and an object can share a GUID: use the function of the right kind. */
int bot_remove_object(const char* gameName, const char* charName, uint32_t guid);
int bot_remove_monster(const char* gameName, const char* charName, uint32_t guid);

/* Drops a random item of the given quality (BotItem.quality: 1 low .. 8 crafted) at the player's feet, as
 * the engine does for a chest reward, with the player's level as item level, and returns its GUID, 0 on
 * failure. The engine may roll another quality when none exists for the item (a unique or set item needs
 * a base that has one): read BotGroundItem.quality to know what was made. */
uint32_t bot_drop_item(const char* gameName, const char* charName, int quality);

/* Sets the player's life and mana in whole points: life is clamped to 1..maxlife and mana to 0..maxmana;
 * pass -1 to leave one of them as it is. */
int bot_set_vitals(const char* gameName, const char* charName, int life, int mana);
/* Sets the gold in the inventory, 0..990000 (the largest inventory limit, level 99). */
int bot_set_gold(const char* gameName, const char* charName, int gold);

/* ---- Faster than real time (server thread; recipe in docs/SPEED.md) ------------------------ */

/* Engine frame rate, default 25. The frame period is 1000 / fps whole milliseconds. */
void bot_set_frame_rate(int fps);
/* Frame counter of a game. */
int bot_game_frame(const char* gameName);
/* One extra server pass: network in, at most one game frame (when one is due), network out. */
void bot_pump_pass(void);

/* ---- Debug and test helpers ---------------------------------------------------------------- */

/* Spawns a monster of class classId at (dx, dy) from the player. Returns its GUID, 0 on failure. */
uint32_t bot_spawn_monster(const char* gameName, const char* charName, int classId, int dx, int dy);
/* Print every read (stats, items, skills, monsters near the player) to stderr. */
void bot_dump_state(const char* gameName, const char* charName);
/* Print the player's level, its rectangle and warps, then the levels chained to it, to stderr. */
void bot_dump_levels(const char* gameName, const char* charName);

#ifdef __cplusplus
}
#endif

#endif /* D2_HEADLESS_BOT_API_H */
