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
 *   - Actions return 1 when the packet was handed to the sender and 0 when no sender is installed or an
 *     argument cannot be encoded in the packet (nothing is sent then).
 * Out-pointers must not be NULL (a NULL out-pointer is treated as an invalid argument).
 *
 * Units: positions are engine coordinates (D2Common GetCoords, the unit of bot_collision). Life
 * and mana are whole points.
 *
 * docs/API.md lists every function by theme. Every engine field and packet layout is cited in docs/API_NOTES.md, with a status saying whether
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
    int strTotal, dexTotal, vitTotal, eneTotal; /* with the bonuses of items, auras and other effects */
} BotStats;

/* Where the character is and how it is doing. */
int bot_self(const char* gameName, const char* charName, BotSelf* out);
/* The figures of the character screen and the gold. */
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
    int typeFlags;    /* monster type word: super unique 0x02, champion 0x04, unique 0x08, minion 0x10, ghostly 0x40 (MONTYPE_*) */
    uint64_t umods;   /* bit n set when the monster has modifier n (MonUMod.txt row: enchants) */
    int res[6];       /* resist stats: physical 36, magic 37, fire 39, lightning 41, cold 43, poison 45; 100 or more = immune */
    int superUnique;  /* SuperUniques.txt row, meaningful only when typeFlags has 0x02 (see bot_super_unique_name) */
    int corpse;       /* BOT_CORPSE_* bits: what skills can still use this body; 0 while alive and once it is used up */
} BotMonster;

/* BotMonster.corpse: the engine's own tests on the target of a corpse skill. All are cleared once a skill has used the body. */
enum {
    BOT_CORPSE_SEARCHABLE = 1, /* Find Item and the other skills that only need a selectable corpse */
    BOT_CORPSE_RAISABLE = 2,   /* Raise Skeleton, Corpse Explosion, Revive (the monster must be one that moves) */
    BOT_CORPSE_REVIVABLE = 4   /* Find Potion, Grim Ward */
};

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
/* Same for a super unique (Bishibosh, The Countess), by BotMonster.superUnique. */
int bot_super_unique_name(int superUnique, char* out, int cap);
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
    int tab;                             /* skill tree of tabSkills (0 to 2), -1 if none */
    int toHit, openWounds, hpRegen, manaRegen, damageReducePct, magicResist, damageReduce, magicReduce;
    int cannotBeFrozen, ignoreDefence, replenishQty;
    int eleDmg;                          /* elemental and magic damage: minimum plus maximum, poison per second */
    int nSkills;                         /* +N to one skill of the player's class (stat 107), at most BOT_AFFIX_SKILLS */
    int skillId[BOT_AFFIX_SKILLS], skillLvl[BOT_AFFIX_SKILLS];
} BotAffix;

typedef enum BotWeaponClass { BOT_WEAPON_MELEE = 0, BOT_WEAPON_BOW = 1, BOT_WEAPON_CROSSBOW = 2, BOT_WEAPON_THROWN = 3 } BotWeaponClass;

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
    int wclass;        /* weapons: BotWeaponClass */
    int minDmg, maxDmg; /* weapon damage as held, enhanced damage included */
    int edPct;         /* enhanced damage percent (stat 17), already in minDmg and maxDmg */
    int defence;       /* armour class (stat 31) */
    int reqStr, reqDex, reqLvl; /* requirements */
    int reqOk;         /* 1 if this character meets the requirements (engine check) */
    int identified, ethereal, runeword, sockets; /* item flags, socket count (stat 194) */
    int mercOk;        /* 1 if the hired mercenary could wear it */
    BotAffix af;       /* magic properties */
    int unid;          /* 1 if the item is not identified */
    int page;          /* inventory page of a stored item: 0 backpack, 3 cube, 4 stash */
    int sellValue;     /* gold a vendor pays now (backpack, stash and ground items, 0 for potions and scrolls) */
    int socketed, starter; /* item flags: has sockets, start item */
    int repairCost;    /* gold a smith asks to repair this item now (worn, in the backpack or the stash), 0 when it needs none */
    int chargeSkill, chargeLevel, charges, chargesMax; /* first charged skill of an identified item ("Level 1 Lower Resist (67/67 Charges)"):
                          Skills.txt row, level, charges left and full; all 0 for none. Select it with the item's GUID as owner (0x3C) */
} BotItem;

typedef struct BotSkill {
    int id;     /* Skills.txt row */
    int level;  /* hard points */
    int bonus;  /* effective bonus computed by the engine (items, shrines, +all skills) */
    int weaponBlocked; /* 1 if the equipped weapons do not allow it now (engine CanUseSkill code 2: a bow skill with a javelin,
                          no quantity left), else 0 */
} BotSkill;

/* Every item the character holds: backpack, belt, body (both weapon sets), cursor, cube and stash. */
int bot_items(const char* gameName, const char* charName, BotItem* out, int cap);
/* The skills the character has. */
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

/* 1 while the player waits for the delay of a spell such as Blizzard or Fissure (the skill icons are red): the engine refuses every
 * spell that has a delay of its own. 0 otherwise, -1 on error. */
int bot_skill_delayed(const char* gameName, const char* charName);

/* 1 when a missile flies from (x0, y0) to (x1, y1) without meeting a wall or a closed door, 0 when it does not, -1 when it cannot be
 * told. Water, lava and low obstacles stop a player, not a missile: they are blocked in bot_collision and clear here. */
int bot_shot_clear(const char* gameName, const char* charName, int x0, int y0, int x1, int y1);

/* ---- Whole-level map ----------------------------------------------------------------------- */

/* The reads above only see the rooms loaded around the player. These read the layout the engine generated for a whole
 * level of the player's act, walked or not: what a player with a revealed map knows. Coordinates are engine
 * coordinates. levelId must be the player's level or one the act already knows (the levels next to it): the calls
 * return 0 (or -1) with BOT_NO_DATA for another one. */

/* Facts of a level from the game's own tables, Normal difficulty. No game needed, only the game data loaded. */
typedef struct BotLevelInfo {
    int waypoint;     /* waypoint number (bot_waypoint_active), -1 for a level without waypoint */
    int monsterLevel; /* level of its ordinary monsters, 0 in a town */
} BotLevelInfo;
int bot_level_info(int levelId, BotLevelInfo* out);
/* Rectangle of a level. Rooms may cover only a part of it. */
int bot_level_rect(const char* gameName, const char* charName, int levelId, int* x, int* y, int* w, int* h);
/* Collision cells of a level in the rectangle (x0, y0, w, h), as bot_collision (0 no room, 1 blocked, 2 free), whether or
 * not the rooms are loaded. Objects (doors, chests) and monsters of rooms never visited do not count as obstacles.
 * Slow (it builds every room of the level once): call it once per level and keep the result. */
int bot_level_map(const char* gameName, const char* charName, int levelId, int x0, int y0, int w, int h, uint8_t* out);

typedef struct BotLevelExit {
    int toLevel; /* level it leads to */
    int x, y;    /* the warp tile when its room was built (after bot_level_map), else the centre of its room */
    int hasWarp; /* 1: a warp unit to interact with (bot_warp_units); 0: walk through */
    int warpClass; /* class id of that warp unit: tells two stairs of one room apart. -1 without a warp */
} BotLevelExit;
/* Exits of a level by warp or passage. A border to a level that this one names as its neighbour is listed once, with
 * hasWarp 0. For levels that touch without naming each other, compare their rectangles. Count, -1 on error. */
int bot_level_exits(const char* gameName, const char* charName, int levelId, BotLevelExit* out, int cap);
/* Position of the waypoint of a level: exact once its room was built, else the centre of the room. */
int bot_level_waypoint(const char* gameName, const char* charName, int levelId, int* x, int* y);

/* A unit the map places at a fixed spot (quest objects, bosses, warps), present or not yet spawned. type is
 * BOT_UNIT_MONSTER, _OBJECT, _ITEM or _WARP. A monster classId past the last MonStats.txt row names a super unique
 * or a random group, and an object classId of BOT_OBJECT_CLASSES or more a random object. */
typedef struct BotPreset { int type, classId, x, y; } BotPreset;
/* Complete after bot_level_map of the level. Count, -1 on error. */
int bot_level_presets(const char* gameName, const char* charName, int levelId, BotPreset* out, int cap);
/* Level id (66 to 72) of the tomb of this game that takes the Horadric Staff, -1 before Act 2 was entered. */
int bot_staff_tomb(const char* gameName, const char* charName);

/* Objects.txt facts of an object class: is it a waypoint, is it a door (bot_objects mode 0 = closed). */
#define BOT_OBJECT_CLASSES 573
int bot_object_is_waypoint(int classId);
int bot_object_is_door(int classId);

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
/* The true tomb of Tal Rasha (level id 66 to 72), whose symbol the quest log shows once the Summoner is dead: 0 before, -1 on error. */
int bot_true_tomb(const char* gameName, const char* charName);
/* Waypoint number (Levels.txt Waypoint column) activated for the player in the current difficulty: 0 or 1, -1 on error. */
int bot_waypoint_active(const char* gameName, const char* charName, int waypointNo);
/* Difficulty of the player's game: 0 Normal, 1 Nightmare, 2 Hell; -1 on error. */
int bot_difficulty(const char* gameName, const char* charName);
/* Raw resistances of the player (ItemStatCost rows 39 fire, 43 cold, 41 lightning, 45 poison), items included, without the
 * difficulty penalty (the game applies it in the damage formula). out[4] = {fire, cold, lightning, poison}. 1, 0 on error. */
int bot_self_resists(const char* gameName, const char* charName, int out[4]);
/* Player stat totals (StatsGetCurrentStat layer 0, the value the character screen reads, items included) for each eD2UnitStat id in
 * ids[0..n): out[i] gets the value of ids[i]. Returns n, 0 on error. */
int bot_self_stats(const char* gameName, const char* charName, const int* ids, int n, int* out);
/* Warp units (unit type 5: tiles and stairs, the targets of packet 0x13) in the rooms around the player. */
int bot_warp_units(const char* gameName, const char* charName, int maxDist, BotObject* out, int cap);
/* The level a warp unit leads to, the name the game shows when the mouse is over the stairs. 0 when unknown, -1 on error. */
int bot_warp_dest(const char* gameName, const char* charName, uint32_t warpId);

/* ---- Town: vendors, gambling (server thread) ----------------------------------------------- */

/* One item an NPC offers. price = gold the server charges for one purchase (buy, or gamble for bot_gamble_items). */
typedef struct BotStoreItem {
    uint32_t id; char code[5]; int kind; int tier; int price; int qty;
    BotItem gear;     /* equipment reads of the item (BotItem equipment fields); bot_gamble_items leaves them 0 */
} BotStoreItem;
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
/* The same facts for the items the hired mercenary wears (bot_merc_items), for example which runeword each forms. */
int bot_merc_extras(const char* gameName, const char* charName, BotItemExtra* out, int cap);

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
/* Let the runewords marked `server` in Runes.txt (Insight, Spirit, Grief...) form in single player games too: clears the mark in the
 * loaded table, no game file is changed. Call once after the server loaded its data. Number of runewords unlocked, -1 without a table. */
int bot_unlock_server_runewords(void);
/* The same for the cube recipes marked `ladder` in CubeMain.txt (the elite upgrade of a unique weapon or armour...). Number of recipes
 * unlocked, -1 without a table. */
int bot_unlock_ladder_recipes(void);

typedef struct BotCubeRecipe { int nin; char in[3][5]; int inQty[3]; char out[5]; int outQty; } BotCubeRecipe;
/* CubeMain.txt recipes whose inputs and first output are named items (rune and gem upgrades). Count, -1 on error. */
int bot_cube_recipes(BotCubeRecipe* out, int cap);

/* ---- Unit states (server thread) ----------------------------------------------------------- */

/* A state is a row of States.txt: a buff, an aura, a curse, a shrine boost, freezing, poison... BOT_STATE_* names the ones a bot
 * usually asks about; any other row works the same way. */
enum {
    BOT_STATE_FREEZE = 1, BOT_STATE_POISON = 2, BOT_STATE_AMPLIFY_DAMAGE = 9, BOT_STATE_FROZEN_ARMOR = 10, BOT_STATE_COLD = 11,
    BOT_STATE_BONE_ARMOR = 14, BOT_STATE_ENCHANT = 16, BOT_STATE_WEAKEN = 19, BOT_STATE_CHILLING_ARMOR = 20, BOT_STATE_STUNNED = 21,
    BOT_STATE_DIM_VISION = 23, BOT_STATE_SHOUT = 26, BOT_STATE_TAUNT = 27, BOT_STATE_CONVICTION = 28, BOT_STATE_ENERGY_SHIELD = 30,
    BOT_STATE_VENOM = 31, BOT_STATE_BATTLE_ORDERS = 32, BOT_STATE_THUNDER_STORM = 38, BOT_STATE_BATTLE_COMMAND = 51,
    BOT_STATE_PREVENT_HEAL = 52, BOT_STATE_UNINTERRUPTABLE = 54, BOT_STATE_IRON_MAIDEN = 55, BOT_STATE_TERROR = 56,
    BOT_STATE_ATTRACT = 57, BOT_STATE_LIFE_TAP = 58, BOT_STATE_CONFUSE = 59, BOT_STATE_DECREPIFY = 60, BOT_STATE_LOWER_RESIST = 61,
    BOT_STATE_OPEN_WOUNDS = 62, BOT_STATE_SHIVER_ARMOR = 88, BOT_STATE_BATTLE_CRY = 89, BOT_STATE_HOLY_SHIELD = 101,
    BOT_STATE_CORPSE_NODRAW = 104, BOT_STATE_CORPSE_NOSELECT = 118, BOT_STATE_SKILL_DELAY = 121, BOT_STATE_SHRINE_ARMOR = 128,
    BOT_STATE_SHRINE_COMBAT = 129, BOT_STATE_SHRINE_RESIST_FIRE = 131, BOT_STATE_SHRINE_SKILL = 134,
    BOT_STATE_SHRINE_MANA_REGEN = 135, BOT_STATE_SHRINE_STAMINA = 136, BOT_STATE_SHRINE_EXPERIENCE = 137,
    BOT_STATE_HURRICANE = 144, BOT_STATE_ARMAGEDDON = 145, BOT_STATE_CYCLONE_ARMOR = 151, BOT_STATE_BURST_OF_SPEED = 157,
    BOT_STATE_FADE = 159
};

typedef struct BotState {
    int id;          /* States.txt row */
    int framesLeft;  /* frames (25 per second) before it ends; -1 for a state without a timer (an aura, a passive) */
} BotState;

/* The states of a player (unit type 0), a monster (1: mercenaries and summons included) or a missile (3), by GUID. Count, -1 when the
 * unit is not found or has no states (objects, items). */
int bot_unit_states(const char* gameName, const char* charName, int unitType, uint32_t guid, BotState* out, int cap);
/* 1 when the unit is in the state, 0 when not, -1 on error. */
int bot_has_state(const char* gameName, const char* charName, int unitType, uint32_t guid, int state);

/* ---- Missiles (server thread) -------------------------------------------------------------- */

typedef struct BotMissile {
    uint32_t id;           /* unit GUID */
    int classId;           /* Missiles.txt row */
    int x, y;              /* where it is now */
    int targetX, targetY;  /* the cell its path aims at */
    int ownerType;         /* unit type of who fired it, -1 when unknown */
    uint32_t ownerId;      /* its GUID */
    int skill, level;      /* the skill and level that made it, 0 for none */
} BotMissile;

/* Missiles (unit type 3) in the rooms loaded around the player, within maxDist. */
int bot_missiles(const char* gameName, const char* charName, int maxDist, BotMissile* out, int cap);

/* ---- Pets and players (server thread) ------------------------------------------------------ */

typedef struct BotPet {
    uint32_t id;       /* unit GUID, as in bot_monsters */
    uint32_t ownerId;  /* GUID of the player it belongs to */
    int petType;       /* PetType.txt row, e.g. 7 for the hired mercenary */
    int classId;       /* MonStats.txt row */
    int x, y;
    int life, maxlife; /* whole points */
} BotPet;

/* The summons and mercenaries of every player of the game: what bot_monsters lists that is not an enemy. */
int bot_pets(const char* gameName, const char* charName, BotPet* out, int cap);

typedef struct BotPlayer {
    uint32_t id;       /* unit GUID */
    char name[16];
    int classId;       /* 0 Amazon, 1 Sorceress, 2 Necromancer, 3 Paladin, 4 Barbarian, 5 Druid, 6 Assassin */
    int level;
    int x, y;
    int life, maxlife; /* whole points */
    int levelId;       /* -1 while between two levels */
    int party;         /* party id, -1 when in none */
} BotPlayer;

/* Every player of the game, the character included. */
int bot_players(const char* gameName, const char* charName, BotPlayer* out, int cap);

/* ---- Skills in hand (server thread) -------------------------------------------------------- */

typedef struct BotSelectedSkills {
    int left, right;               /* Skills.txt rows, -1 for none */
    uint32_t leftItem, rightItem;  /* the item whose charges they are, BOT_SKILL_OWNER_SELF for the character's own skill */
} BotSelectedSkills;

/* The skills on the two mouse buttons. */
int bot_selected_skills(const char* gameName, const char* charName, BotSelectedSkills* out);

typedef struct BotHotkey {
    int slot;          /* 0..15 */
    int skill;         /* Skills.txt row */
    int leftHand;      /* 1 for the left button */
    uint32_t item;     /* the item whose charges it uses, BOT_SKILL_OWNER_SELF for the character's own skill */
} BotHotkey;

/* The skill hotkeys that are set. Count. */
int bot_hotkeys(const char* gameName, const char* charName, BotHotkey* out, int cap);
/* 0 with the first weapon set in hand, 1 with the second (bot_weapon_swap changes it), -1 on error. */
int bot_weapon_set(const char* gameName, const char* charName);

typedef struct BotCharge {
    int skill;             /* Skills.txt row */
    int level;
    int charges, max;      /* left and full */
} BotCharge;

/* Every charged skill of one item, by GUID (held, on the ground or for sale). Nothing for an unidentified item. Count, -1 when the
 * item is not found. */
int bot_item_charges(const char* gameName, const char* charName, uint32_t itemId, BotCharge* out, int cap);

/* ---- Object details (server thread) -------------------------------------------------------- */

typedef enum BotShrine {
    BOT_SHRINE_REFILL = 1, BOT_SHRINE_HEALTH = 2, BOT_SHRINE_MANA = 3, BOT_SHRINE_LIFE_FOR_MANA = 4, BOT_SHRINE_MANA_FOR_LIFE = 5,
    BOT_SHRINE_ARMOR = 6, BOT_SHRINE_COMBAT = 7, BOT_SHRINE_RESIST_FIRE = 8, BOT_SHRINE_RESIST_COLD = 9,
    BOT_SHRINE_RESIST_LIGHTNING = 10, BOT_SHRINE_RESIST_POISON = 11, BOT_SHRINE_SKILL = 12, BOT_SHRINE_MANA_REGEN = 13,
    BOT_SHRINE_STAMINA = 14, BOT_SHRINE_EXPERIENCE = 15, BOT_SHRINE_ENIRHS = 16, BOT_SHRINE_PORTAL = 17, BOT_SHRINE_GEM = 18,
    BOT_SHRINE_FIRE = 19, BOT_SHRINE_MONSTER = 20, BOT_SHRINE_EXPLODING = 21, BOT_SHRINE_POISON = 22
} BotShrine;

typedef struct BotObjectInfo {
    int classId;          /* Objects.txt row */
    int mode;             /* 0 neutral (unused), 1 operating, 2 opened or used up */
    int shrine;           /* BotShrine of a shrine (Shrines.txt code), -1 for any other object */
    int portalLevel;      /* level a town portal or red portal leads to, 0 for any other object */
} BotObjectInfo;

/* What the mouse over an object shows: which shrine it is, where a portal leads. */
int bot_object_info(const char* gameName, const char* charName, uint32_t guid, BotObjectInfo* out);

/* ---- Map seed ------------------------------------------------------------------------------ */

/* Forces the map seed of the games created afterwards. Call from the server thread. */
void bot_set_seed(uint32_t seed);
/* The map seed of a running game (two words). */
int bot_game_seed(const char* gameName, uint32_t* low, uint32_t* high);

/* ---- Actions (client packets) ---------------------------------------------------------------- */

/* Every client packet the engine handles (D2Game/Player/PlayerMsg.cpp) has a wrapper below, except the handlers
 * that do nothing in 1.14d (0x42, 0x43, 0x45, 0x52) and the dead stubs (0x22, 0x2C, 0x2D, 0x2E, 0x39); the list,
 * with each layout and what was verified in a run, is in docs/API_NOTES.md, and docs/PACKETS.md names the
 * example bot that sends each packet. Each wrapper only builds the packet: the server checks it (range, item on
 * the cursor, gold, ...) and silently ignores one it refuses, so read the state to know what happened.
 * Return value: 1 when the packet was handed to the sender, 0 when no sender is installed or an argument cannot
 * be encoded (it is then not sent). */

/* The host installs the function that sends client packets to the server. */
typedef void (*BotSendFn)(const uint8_t* data, size_t size);
void bot_set_sender(BotSendFn fn);

/* Unit types of the packets that target a unit (eD2UnitType). */
enum { BOT_UNIT_PLAYER = 0, BOT_UNIT_MONSTER = 1, BOT_UNIT_OBJECT = 2, BOT_UNIT_MISSILE = 3, BOT_UNIT_ITEM = 4, BOT_UNIT_WARP = 5 };
/* Owner of a skill in 0x3C and 0x51: the player's own skill (item skills use the item's GUID). */
#define BOT_SKILL_OWNER_SELF 0xFFFFFFFFu

/* -- Joining and leaving (handled by the network layer, D2Game/Game/CCmd.cpp, before PlayerMsg) -- */
/* 0x68: game logon. joinHash is the value the realm's validate_join checks, gameId the id rd_game_create returned,
 * charClass the class byte of the save (offset 0x28), charName 2..15 characters. Version byte 0x0e. 37 bytes. */
int bot_game_logon(uint32_t joinHash, uint16_t gameId, uint8_t charClass, const char* charName);
int bot_enter_game(void);   /* 0x6B: enter the game once the character was delivered */
int bot_leave_game(void);   /* 0x69: leave the game; the engine saves the character (rd_character_save) */

/* -- Movement -- */
int bot_walk_to(int x, int y);                              /* 0x01: walk to a location */
int bot_walk_to_unit(int unitType, uint32_t guid);          /* 0x02: walk to a unit (within 50 cells) */
int bot_move_to(int x, int y);                              /* 0x03: run to a location */
int bot_run_to_unit(int unitType, uint32_t guid);           /* 0x04: run to a unit (within 50 cells) */
int bot_start_running(void);                                /* 0x53: walking character starts running (needs stamina) */
int bot_stop_running(void);                                 /* 0x54: running character walks */
/* 0x5F: tell the server where the client thinks the character is. 5 to 14 or 46+ cells away: the character walks
 * there; 15 to 45 cells and reachable: the server moves it at once (then refuses again for 5 seconds). */
int bot_sync_position(int x, int y);
int bot_keepalive(void);                                    /* 0x0B: no-op the client sends to keep the line busy */

/* -- Skills -- */
/* 0x3C: select the left (left != 0) or right skill. owner = BOT_SKILL_OWNER_SELF, or the GUID of the item that
 * grants the skill. The skill must be known (hard points or item bonus). */
int bot_select_skill(int skillId, int left, uint32_t owner);
int bot_attack_unit(uint32_t monsterGuid);                  /* 0x06 on a monster: kept from the first version */
int bot_left_skill_at(int x, int y);                        /* 0x05: left skill on a location */
int bot_left_skill_on_unit(int unitType, uint32_t guid);    /* 0x06: left skill on a unit; walks in range first */
int bot_left_skill_on_unit_hold(int unitType, uint32_t guid); /* 0x07: the same with shift held: does not move */
int bot_left_skill_at_repeat(int x, int y);                 /* 0x08: left skill on a location, mouse held */
int bot_left_skill_on_unit_repeat(int unitType, uint32_t guid);      /* 0x09: 0x06 with the mouse held */
int bot_left_skill_on_unit_hold_repeat(int unitType, uint32_t guid); /* 0x0A: 0x07 with the mouse held */
int bot_right_skill_at(int x, int y);                       /* 0x0C: right skill on a location */
int bot_right_skill_on_unit(int unitType, uint32_t guid);   /* 0x0D: right skill on a unit; walks in range first */
int bot_right_skill_on_unit_hold(int unitType, uint32_t guid); /* 0x0E: the same with shift held */
int bot_right_skill_at_repeat(int x, int y);                /* 0x0F: right skill on a location, mouse held */
int bot_right_skill_on_unit_repeat(int unitType, uint32_t guid);      /* 0x10: 0x0D with the mouse held */
int bot_right_skill_on_unit_hold_repeat(int unitType, uint32_t guid); /* 0x11: 0x0E with the mouse held */
int bot_stop_channel_skill(void);                           /* 0x12: stop a channelled skill (clears the Inferno state) */
int bot_skill_point(int skillId);                           /* 0x3B: spend one skill point */
/* 0x3A: spend count (1..100) stat points on stat 0 strength, 1 energy, 2 dexterity or 3 vitality. */
int bot_stat_points(int stat, int count);
/* 0x51: put a skill on hotkey slot 0..15 (left != 0: left-hand); skillId -1 clears the slot. skillId 0..0x7FFE. */
int bot_set_hotkey(int hotkey, int skillId, int left, uint32_t owner);

/* -- Units, objects and NPCs -- */
/* 0x13: interact with a unit: talk to an NPC (1), use an object such as a chest, waypoint, stash or portal (2),
 * pick up an item (4), take a warp tile or stairs (5). The character walks there first. */
int bot_interact(int unitType, uint32_t guid);
int bot_activate_object(uint32_t objectGuid);               /* 0x3D: operate an object within 10 cells (doors) */
int bot_npc_open(uint32_t npcGuid);                         /* 0x2F: start the NPC's dialogue after 0x13 (within 10 cells) */
int bot_npc_close(uint32_t npcGuid);                        /* 0x30: end the NPC dialogue (quest callbacks run) */
int bot_npc_dialog(uint32_t npcGuid, int messageId);        /* 0x31: report the dialogue line the client showed (quest steps) */
/* 0x38: choose an NPC menu entry: 1 trade, 2 gamble, 3 hire; another value with an item on the cursor reaches the
 * quest-reward branch (Larzuk's socket, Anya's name), itemGuid that item, else 0. */
int bot_npc_menu(uint32_t npcGuid, int menu, uint32_t itemGuid);
int bot_heard_welcome(int npcClassId);                      /* 0x4D: clear the "intro heard" flag of an NPC class */
/* 0x59: ask an NPC that can be moved (MonStats interact and npc flags) within 50 cells to walk to (x, y). */
int bot_move_npc(int unitType, uint32_t guid, int x, int y);
int bot_request_quest_status(void);                         /* 0x40: the server resends the quest log */
int bot_quest_seen(int questId);                            /* 0x58: mark a quest's completion as seen (grey box) */
int bot_read_quest_item(uint32_t itemGuid);                 /* 0x3E: read a quest item (scroll, book) within 10 cells */
int bot_cutscene_done(void);                                /* 0x48: the act cutscene ended */
/* 0x44: put the staff into the orifice object (Act 2). mode 3 checks that staffGuid is on the cursor, 2 does not. */
int bot_staff_in_orifice(uint32_t objectGuid, uint32_t staffGuid, int mode);
int bot_request_unit_update(int unitType, uint32_t guid);   /* 0x4B: the server resends a unit near the player (own player: type 0) */
/* 0x49: travel through the waypoint object (within 10 cells, 22 for a Sorceress) to an activated level of the
 * act; levelId 0 closes the menu. */
int bot_take_waypoint(uint32_t waypointGuid, int levelId);
int bot_respawn(void);                                      /* 0x41: a dead player respawns in town */

/* -- Trade, repair, gamble, mercenary -- */
/* 0x32: buy itemGuid from the open store (bot_store_items, after the trade menu) or, with tab 2, gamble it
 * (bot_gamble_items). multibuy fills the belt with potions. cost is ignored by the server, which prices the item. */
int bot_buy_item(uint32_t npcGuid, uint32_t itemGuid, int tab, int multibuy, int cost);
/* 0x33: sell a backpack item to the open store. mode = the item's animation mode, 0 for a stored item. */
int bot_sell_item(uint32_t npcGuid, uint32_t itemGuid, int mode);
int bot_identify_all(uint32_t npcGuid);                     /* 0x34: Cain identifies the backpack */
/* 0x35: repair every item (all != 0) or the one item itemGuid, at a smith (Charsi, Fara, Hratli, Halbu, Larzuk). */
int bot_repair(uint32_t npcGuid, uint32_t itemGuid, int all);
int bot_hire_merc(uint32_t npcGuid, int nameId);            /* 0x36: hire the offer with that name id (bot_merc_offers) */
int bot_identify_gamble(uint32_t itemGuid);                 /* 0x37: identify the item just gambled */
/* 0x62: revive the dead mercenary (expansion). Send it only when bot_merc says has and not alive: the engine does not check, and a
 * living mercenary is gone after it. */
int bot_revive_merc(uint32_t npcGuid);
/* 0x61: with an item on the cursor, give it to the mercenary; with an empty cursor, take the mercenary's item at
 * bodyLoc to the cursor. An unidentified item is refused, and the packet is ignored while a skill is current (walk first). */
int bot_merc_item(int bodyLoc);
/* 0x46: send the mercenary (its GUID, bot_merc) to a unit, for example a monster to attack. */
int bot_merc_interact(uint32_t mercGuid, int unitType, uint32_t guid);
int bot_merc_move(uint32_t mercGuid, int x, int y);         /* 0x47: send the mercenary to a location within 50 cells */

/* -- Items: cursor, grid, body -- */
/* 0x16: pick up a ground item (bot_ground_items) into the inventory. The character walks to the item first,
 * so the item shows up in bot_items a few frames later, when the bags have room. */
int bot_pickup_item(uint32_t itemGuid);
int bot_pickup_item_to_cursor(uint32_t itemGuid);           /* 0x16 with param 1: the item lands on the cursor */
int bot_drop_cursor_item(uint32_t itemGuid);                /* 0x17: drop the cursor item to the ground */
/* 0x18: put the cursor item into a grid at cell (x, y). page 0 backpack, 3 cube, 4 stash (in town, stash open). */
int bot_item_to_grid(uint32_t itemGuid, int x, int y, int page);
int bot_item_to_cursor(uint32_t itemGuid);                  /* 0x19: take a grid item to the cursor (empty cursor) */
/* Body locations: 1 head, 2 neck, 3 torso, 4 right hand, 5 left hand, 6 right ring, 7 left ring, 8 belt, 9 feet, 10 gloves. */
int bot_equip(uint32_t itemGuid, int bodyLoc);              /* 0x1A: cursor item to an empty body slot */
/* 0x1B: cursor item to hand bodyLoc (4 or 5) when the other hand holds an item that must come off with it. */
int bot_equip_remove_opposite(uint32_t itemGuid, int bodyLoc);
int bot_unequip(int bodyLoc);                               /* 0x1C: worn item at bodyLoc to the cursor */
int bot_swap_equipped(uint32_t itemGuid, int bodyLoc);      /* 0x1D: cursor item swapped with the worn item, which lands on the cursor */
/* 0x1E: cursor item into hand bodyLoc (4 or 5) when both hands are used (a two-handed weapon over two items). */
int bot_double_swap_equipped(uint32_t itemGuid, int bodyLoc);
/* 0x1F: cursor item placed at (x, y) of the grid in place of gridItemGuid, which goes to the cursor. */
int bot_swap_cursor_grid(uint32_t cursorItemGuid, uint32_t gridItemGuid, int x, int y);
/* 0x60: switch to the other weapon set (expansion). Ignored while a skill is current, for example right after a cast: walk first. */
int bot_weapon_swap(void);
int bot_drop_gold(uint32_t selfGuid, int amount);           /* 0x50: drop gold from the inventory (selfGuid: bot_self uid) */

/* -- Items: use, belt, stacks, sockets, cube -- */
/* 0x26: drink a potion. Verified in a run for a belt potion (docs/API_NOTES.md). Scrolls and
 * tomes use packet 0x20, which needs the player's coordinates. */
int bot_use_potion(uint32_t itemGuid);
int bot_use_potion_on_merc(uint32_t itemGuid);              /* 0x26 with arg 1: give the potion to the mercenary */
/* 0x20: use an item of the inventory at (x, y) within 50 cells of the player: scrolls, tomes, the cube (opens it),
 * quest items. Pass the player's own position for a town portal or an identify scroll. */
int bot_use_item_at(uint32_t itemGuid, int x, int y);
/* 0x27: use usedItemGuid (identify scroll or tome, not on the cursor) on targetItemGuid. The first packet only arms the
 * scroll, as the client's identify cursor does; send it a second time to read it. */
int bot_use_item_on_item(uint32_t targetItemGuid, uint32_t usedItemGuid);
int bot_stack_items(uint32_t itemGuid, uint32_t intoGuid);  /* 0x21: merge two stacks of the same item (keys, arrows) */
/* 0x23: put the cursor item (a potion or scroll) into belt slot row * 4 + column. */
int bot_item_to_belt(uint32_t itemGuid, int slot);
int bot_belt_to_cursor(uint32_t itemGuid);                  /* 0x24: take a belt item to the cursor */
int bot_swap_belt_item(uint32_t cursorItemGuid, uint32_t beltItemGuid); /* 0x25: cursor item swapped with a belt item */
int bot_item_to_belt_auto(uint32_t itemGuid);               /* 0x63: move a backpack potion to the first free belt slot */
int bot_scroll_to_book(uint32_t scrollGuid, uint32_t bookGuid); /* 0x29: put a scroll into its tome */
int bot_socket_item(uint32_t cursorItemGuid, uint32_t targetGuid); /* 0x28: socket the cursor gem, rune or jewel into an item */
int bot_item_to_cube(uint32_t itemGuid, uint32_t cubeGuid); /* 0x2A: put the cursor item into the cube (anywhere in it) */
/* 0x4F: click a button of an open window. param: the gold amount of the stash buttons, else 0. */
int bot_click_button(int button, int param);
#define BOT_BUTTON_STASH_CLOSE 18
#define BOT_BUTTON_STASH_WITHDRAW 19
#define BOT_BUTTON_STASH_DEPOSIT 20
#define BOT_BUTTON_CUBE_CLOSE 23
#define BOT_BUTTON_CUBE_TRANSMUTE 24
int bot_transmogrify_item(uint32_t itemGuid);               /* 0x4C: the item-transmogrify hook (skill state), 0xFFFFFFFF for none */

/* -- Chat and party -- */
/* 0x15: say message to every player, or whisper it when target is a character name ("" or NULL: everyone).
 * message: 1..255 bytes, target: 0..15 bytes; longer ones are refused (0). */
int bot_chat(const char* message, const char* target);
int bot_overhead_message(const char* message);              /* 0x14: text over the character's head, 1..255 bytes */
int bot_emote(int emoteId);                                 /* 0x3F: play an emote sound, 0x19..0x20 */
/* 0x5D: party screen switch (on = 0 or 1) about another player: action 1 loot corpse, 2 mute, 3 squelch, 4 hostile. */
int bot_party_toggle(int action, int on, uint32_t playerGuid);
/* 0x5E: party action about another player: 6 invite, 7 cancel the invitation, 8 accept, 9 leave the party. */
int bot_party_action(int action, uint32_t playerGuid);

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
/* Drops one item of the given code (Weapons.txt, Armor.txt or Misc.txt, for example "box" the Horadric Cube, "tbk" a
 * tome of town portal, "gcv" a chipped amethyst) and quality (1..8, as bot_drop_item) at the player's feet, as the
 * engine does for an item a skill creates, and returns its GUID, 0 for an unknown code or no room on the ground. */
uint32_t bot_drop_item_code(const char* gameName, const char* charName, const char* code, int quality);

/* Sets the player's life and mana in whole points: life is clamped to 1..maxlife and mana to 0..maxmana;
 * pass -1 to leave one of them as it is. */
int bot_set_vitals(const char* gameName, const char* charName, int life, int mana);
/* Sets the gold in the inventory, 0..990000 (the largest inventory limit, level 99). */
int bot_set_gold(const char* gameName, const char* charName, int gold);
/* Writes one stat of the player (ItemStatCost.txt row, the value as stored: life, mana and stamina in 1/256). Raising the level (12),
 * the unspent stat points (4) or skill points (5) lets a scenario learn any skill with bot_skill_point. The next experience gain
 * recomputes the level from the experience. 0 on error. */
int bot_set_stat(const char* gameName, const char* charName, int stat, int value);
/* Marks an item identified, wherever it is. 0 when not found. */
int bot_identify_item(const char* gameName, const char* charName, uint32_t itemId);
/* Removes an item lying on the ground near the player. 0 when not found. */
int bot_remove_ground_item(const char* gameName, const char* charName, uint32_t itemId);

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
