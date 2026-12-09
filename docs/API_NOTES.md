# API notes: engine sources and packet layouts

Where each read and action of [`src/bot_api.h`](../src/bot_api.h) comes from. Engine paths are relative to the `Source` folder of Redivivus at the pinned commit `950fbe79b8ee`. Struct offsets in the engine headers are those of the original 32-bit build; this build uses 8-byte pointers, so the API reads fields by name, never by raw offset.

Status legend:

- **Verified**: exercised by the example bot or a test of this repository, with the value checked (how is given in the row).
- **Seen**: seen working in an earlier bot that is not part of this repository; not reproducible from here yet.
- **Layout read**: field or packet layout read in the engine source, not exercised.
- **Guess**: inferred, not checked against the source or a run.

All reads run on the server thread inside `on_tick`, with the game locked through `QSERVER_FindAndLockGame`.

## Players, units and rooms

| Read | Engine source | Status |
| :-- | :-- | :-- |
| Game lookup by name, lock, unlock | `D2Game/Game/Server.h` (`QSERVER_FindGameTokenByName`, `QSERVER_FindAndLockGame`, `Unlock`) | Verified (every run) |
| Client list `pClient`, `pNext`, `szCharName`, `pPlayer` | `D2Client/D2ClientStrc.h:95,108,156` | Verified |
| Unit type, class id, GUID, animation mode, room list link `pRoomNext` | `D2Common/D2UnitStrc.h:131-135,180` | Verified |
| Unit type 1 = monster, 2 = object | `D2Common/D2UnitStrc.h:131` | Verified |
| Animation mode union: monster view `eMonsterMode` (0 death, 1 neutral, 12 dead), player view (7 and 8 attack) | `D2Common/D2UnitStrc.h:118-121`, `D2Headers/d2_enums.h:3818-3819` | Verified (attack modes drive the example bot's swing timing) |
| Player room, position | `D2Common/Units/Units.h:63,69` (`GetCoords`, `UNITS_GetRoom`) | Verified |
| Rooms around the player: `ppRoomList`, `nRoomListCount`, `pUnitList` | `D2Common/D2RoomStrc.h:42,51,60` | Verified |

## Stats

Stat ids from `D2Headers/d2_enums.h:14589-14660`, read with `SERVER_GetUnitStat` (`D2Common/Stats/StatsEx.h:68`) or, for base values, `STATLIST_GetBaseStatValue` (`StatsEx.h:91`).

| Read | Stat | Status |
| :-- | :-- | :-- |
| Life, max life | 6, 7, fixed point (`>> 8`) | Verified: a level 1 Barbarian reads 55/55, its CharStats.txt value; a spawned Fallen reads raw 768 = 3 << 8 with max life 3 |
| Mana, max mana | 8, 9, fixed point (`>> 8`) | Verified: 10/10 for the Barbarian |
| Level, experience | 12, 13 | Verified: experience rises from 0 to 18 or 21 after a kill |
| Gold, stash gold | 14, 15 | Verified (0 at level 1) |
| Unspent stat and skill points | 4, 5 | Verified for 0 only |
| Base strength, energy, dexterity, vitality | `STATLIST_GetBaseStatValue(pStatsEx, 0..3, 0)` | Verified: 30, 10, 20, 25 for the Barbarian |
| Durability, max durability | 72, 73 | Verified: 100% on the starting weapon and shield, -1 without durability |
| Quantity | 70 | Guess: absent on the starting scrolls (reported as 1); tomes not tested |
| Physical resist | 36 (`>= 100` = physically immune) | Layout read |

## Monsters

| Read | Engine source | Status |
| :-- | :-- | :-- |
| Alignment | `D2MonStatsTxt::Align` (`D2Common/D2MonStatsTxt.h:110`) | Verified: hostile Fallen 0, town NPCs 1 |
| NPC, flying, never-count flags | `D2MonStatsTxt` bit flags (`D2MonStatsTxt.h:36-60`) | Verified for `npc` (1 on town NPCs, 0 on a Fallen); the others Layout read |
| Champion, unique, super unique | `D2UnitDataMonsterStrc::eMonsterType` (`D2Common/Unit.h:186`) with `MONTYPE_SUPERUNIQUE` 2, `MONTYPE_CHAMPION` 4, `MONTYPE_UNIQUE` 8 (`D2Headers/d2_enums.h:2344-2351`) | Layout read (no champion or unique met in a run yet) |
| Support caster (shaman classes) | Class ids 58-62, 278, 279, 645-647 (`d2_enums.h:3895-3899,4084-4085,4398-4400`) | Layout read. Blood Raven's class id is not in the enum, so she is not included |
| MonStats.txt hit points | `aMinHP[0]`, `aMaxHP[0]` (`D2MonStatsTxt.h:126-127`), rows `pTxtMonStats`, count `nTxtMonStatsSize` (`D2Common/D2Common.h:643-645`) | Verified as the raw table values. The engine scales them by the monster level (MonLvl.txt) at spawn, so they are not a monster's actual life: a level 1 Fallen has 3 life for a table range of 21 to 61 |
| Monster name | `D2MonStatsTxt::NameStr`, resolved with `D2Lang::StrTable::strtable::GetLocaleString` as the server does (`D2Game/Game/Server.cpp:1575`) | Verified: Charsi, Akara, Kashya, Warriv, Quill Rat |
| Spawn (test helper) | `SpawnMonsterAtRoomPos(game, room, x, y, classId, mode, radius, flags)` (`D2Game/Monster/Create.h`); Fallen = 19 (`d2_enums.h:3860`), mode 1 = neutral | Verified |

## Items and skills

| Read | Engine source | Status |
| :-- | :-- | :-- |
| Item list | `D2UnitStrc::pInventory`, `INVENTORY_GetFirstItem`, `INVENTORY_GetNextItem` (`D2UnitStrc.h:157`, `Inventory/Inventory.h:210,295`) | Verified: 8 starting items |
| Item code | `ITEM_GetItemsTxt_szCode`, 4 characters, space padded (`Items/Items.h:455`) | Verified: `hax`, `buc`, `hp1`, `tsc`, `isc` |
| Item location | Item animation mode: 0 container, 1 equipped, 2 belt (`d2_enums.h:3100-3108`) | Verified |
| Inventory cell, belt column | `pPath.pStaticPath` to `D2StaticPathStrc.nPosX/nPosY` (`D2Common/D2Common.h:7680-7685`, read through a local mirror struct) | Verified for the first belt row (column = x); other rows Guess |
| Body location | `D2UnitDataItemStrc::eBodyLoc` (`D2Common/Unit.h:129`) | Verified: weapon 4, shield 5 |
| Item kind and tier | `bot_item_kind`, Misc.txt codes | Verified for `hp1`, `tsc`, `isc` in runs; the other codes are covered by unit tests of the table only |
| Skills and hard points | `pSkillsList->pFirstSkill`, `D2SkillStrc::pNext/pRecord/nLevel` (`D2Common/D2SkillStrc.h:23-40`), id `D2SkillsTxt::skill` | Verified: ids 0-5 and 217-220 at level 1 |
| Skill bonus | `D2Common::Skills::GetSkillBonus` (items, shrines, +all skills), not the raw `nLevelBonus` field | Seen |
| Usable in town | `D2SkillsTxt::InTown` (`D2Common/D2Common.h:7389`); the server refuses town-disabled skills at `D2Game/Skills/SkillsServer.cpp:3800-3806` | Verified: Attack (skill 0) reads 0 |

## Levels, map and objects

| Read | Engine source | Status |
| :-- | :-- | :-- |
| Level id of the player's room | `DRLGROOM_GetLevelIdFromRoom` (`D2Common/Dungeon/Dungeon.h:101`); ids in `d2_enums.h:3499-3500` | Verified: 1 Rogue Encampment, 2 Blood Moor |
| Loaded levels | `D2RoomStrc::pRoomEx->pLevel`, then `D2DrlgLevelStrc::pLevelNext` (`D2Common/Drlg/D2DrlgLevelStrc.h:69,79,83`) | Verified: the town and the three levels around it |
| Level rectangle | `sCoordinatesAndSize` in tiles, times 5 for engine coordinates (`D2DrlgCoordsStrc.h:20-23`) | Verified (the example bot walks to the centre and corners of Blood Moor) |
| Warps | `sWarpCoordinates.anX/anY[9]`, `nEntriesCount`, already in engine coordinates (`D2DrlgLevelStrc.h:43-45`) | Verified: one warp for the town and for Blood Moor, two for the Cold Plains |
| Level name | `D2LevelsTxt::LevelName` (`D2Common/Skills/Skills.h:251-289`), rows `pTxtLevels`, count `nTxtLevelsSize` (`D2Common/D2Common.h:723-724`) | Verified: Rogue Encampment, Blood Moor |
| Collision | Room bounds `D2RoomStrc::sCoords` (`D2RoomStrc.h:59`, `D2DrlgRoomCoordsStrc.h:20-24`); per cell `CheckCollision_BlockPlayerMissile` with `COLLIDE_BLOCK_PLAYER \| COLLIDE_WALL` (`D2Common/Collision.h:58`) | Verified (path planning in every run) |
| Objects | Unit type 2 in the same room walk; class id = Objects.txt row | Seen: Town Portal (class 59) after reading a scroll |
| Map seed | `GAME_SetForcedGameSeed` (`D2Game/Game/Server.cpp:434`); seed of a game `SGAMEDATA::pInitSeed` | Verified: the same seed gives the same level layout |

## Actions (client packets)

Layouts from `D2Game/Player/PlayerMsg.h` and `PlayerMsg.cpp`. Multi-byte fields are little endian.

| Function | Packet | Status |
| :-- | :-- | :-- |
| `bot_move_to` | `03 x:u16 y:u16` (run to location) | Verified |
| `bot_attack_unit` | `06 unitType:u32 (1 = monster) guid:u32` (left skill on entity, `PlayerMsg.cpp:200-228`) | Verified: kills |
| `bot_use_potion` | `26 itemGuid:u32 arg:i32 = 0 unused:u32 = 0`, 13 bytes (`D2GSPacketClt0x26_UseItemAtPlayerCoords`, `PlayerMsg.h:355`) | Verified for a belt potion by `BOT_STAGE=P`: the potion leaves the inventory. Not tested for an inventory potion |

Packet `0x20` (`20 itemGuid:u32 x:i32 y:i32`, `PlayerMsg.h:955`) is the one for scrolls, tomes and quest items. It checks that x, y are near the player: with zero coordinates it does nothing, so it cannot drink a belt potion.

### Packets not wrapped by the API

A host can send these itself through its sender.

| Packet | Layout | Status |
| :-- | :-- | :-- |
| Select left skill | `3C skill:u32 (id \| 0x80000000) owner:u32 (0xFFFFFFFF)` (`PlayerMsg.cpp:3671-3693`) | Seen for Attack (skill 0) |
| Spend a skill point | `3B skill:u16` (`PlayerMsg.cpp:3622`) | Layout read |
| Spend stat points | `3A stat:u8 extra:u8` (low byte stat, high byte count - 1; stats 0 str, 1 ene, 2 dex, 3 vit) (`PlayerMsg.cpp:3597-3610`) | Layout read |
| Use a scroll or tome | `20 itemGuid:u32 x:i32 y:i32` with the player's coordinates | Seen: a town portal opens |
| Interact (portal, NPC) | `13 unitType:u32 (2 object, 1 monster) guid:u32` (`PlayerMsg.cpp:2578`) | Seen for a town portal, both ways |
| Cancel an NPC dialog | `30 unitType:u32 guid:u32` (`PlayerMsg.cpp:3437`) | Layout read |
| Refresh own state | `4B unitType:u32 (0 = player) guid:u32` (`PlayerMsg.cpp:4078-4103`) | Seen |
| Quit the game | `69` | Verified |
| Game logon, enter game | `68` (hash, game id, class, version `0x0e`, name at offset `0x15`), then `6B` | Verified (see `examples/simple_bot.cpp`) |

## Not covered

Flying and burrowed monster states, elemental immunities, vendors and repair, item pickup and chests, potion effect state, and line-of-sight blocking for ranged attacks are not read by the API.
