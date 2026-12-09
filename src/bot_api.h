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

/* ---- Items and skills ---------------------------------------------------------------------- */

typedef enum BotItemKind {
    BIK_OTHER = 0, BIK_HEALTH, BIK_MANA, BIK_REJUV, BIK_TP_SCROLL, BIK_ID_SCROLL, BIK_TP_TOME, BIK_ID_TOME, BIK_BELT
} BotItemKind;
typedef enum BotItemLoc { BIL_INVENTORY = 0, BIL_EQUIPPED = 1, BIL_BELT = 2, BIL_OTHER = 9 } BotItemLoc;

typedef struct BotItem {
    uint32_t id;   /* unit GUID */
    char code[5];  /* item code, NUL-terminated, e.g. "hp1" */
    int kind;      /* BotItemKind */
    int tier;      /* potions: 1..5 (rejuvenation: 1 small, 2 full), else 0 */
    int loc;       /* BotItemLoc */
    int x, y;      /* grid cell in the inventory, or in the belt (belt column = x) */
    int bodyLoc;   /* equipped items: body location, else 0 */
    int qty;       /* quantity stat (scrolls, tomes), 1 when the item has none */
    int durPct;    /* 100 * durability / max durability, -1 if the item has no durability */
    int quality;   /* 1 low, 2 normal, 3 superior, 4 magic, 5 set, 6 rare, 7 unique, 8 crafted (ItemQuality), 0 if unknown */
    char name[64]; /* name as the game shows it, UTF-8: base item, with the magic affixes, the rare name, or the unique or
                      set name; "" if the tables are not loaded. Read from the game's own data files at run time */
} BotItem;

typedef struct BotSkill {
    int id;     /* Skills.txt row */
    int level;  /* hard points */
    int bonus;  /* effective bonus computed by the engine (items, shrines, +all skills) */
} BotSkill;

int bot_items(const char* gameName, const char* charName, BotItem* out, int cap);
int bot_skills(const char* gameName, const char* charName, BotSkill* out, int cap);
/* Skills.txt "town" column of a skill: 1 if it can be used in town, 0 if not. */
int bot_skill_town(int skillId);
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
