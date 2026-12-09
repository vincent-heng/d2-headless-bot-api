# API notes (src/bot_api.h)

Engine paths are relative to the `Source` directory of Redivivus at the pinned commit (see README). All reads run on the server thread inside `on_tick`, under `QSERVER_FindAndLockGame`.

## Perception (`bot_api.cpp`)

| Item | Source |
| :-- | :-- |
| Client list walk, `pClient`, `pNext`, `szCharName[16]` (0x0D), `pPlayer` (0x174) | `D2Client/D2ClientStrc.h:95,108,156`; same walk as `bot_api.cpp` |
| Unit type (0x00), class id (0x04), GUID (0x0C), anim mode (0x10), room-list link `pRoomNext` (0xE8) | `D2Common/D2UnitStrc.h:131-135,180` |
| Anim mode is a union, monster view `eMonsterMode`; Death=0, Neutral=1 | `D2Common/D2UnitStrc.h:118-121`, `D2Headers/d2_enums.h:3818-3819` |
| Unit type 1 = monster | `D2Common/D2UnitStrc.h:131` |
| Nearby rooms: `ppRoomList` (0x00), `nRoomListCount` (0x24), `pUnitList` (0x74) | `D2Common/D2RoomStrc.h:42,51,60` |
| Player room | `D2Common/Units/Units.h:69` (`UNITS_GetRoom`) |
| Position | `D2Common/Units/Units.h:63` (`GetCoords`) |
| Stats: hitpoints 6, maxhp 7, level 12, experience 13 | `D2Headers/d2_enums.h:14593-14600`; getter `D2Common/Stats/StatsEx.h:68` (`SERVER_GetUnitStat`) |
| Life is fixed point, `>> 8` | assumption, not verified (not verified) |
| Spawn (test helper) | `D2Game/Monster/Create.h` `SpawnMonsterAtRoomPos(pGame, pRoom, x, y, classId, mode, radius, flags)`; Fallen = 19 (`d2_enums.h:3860`), mode Neutral = 1 |

## Actions (`src/bot_actions.cpp`, client packets over the raw stream)

| Action | Packet | Source |
| :-- | :-- | :-- |
| `bot_move_to` | `03 xLo xHi yLo yHi` | `src/bot_actions.cpp`, accepted by the server |
| `bot_attack_unit` | `06 type(u32=1) guid(u32)` | `D2Game/Player/PlayerMsg.cpp:200-228` dispatch, layout from `PlayerMsg.h` (`SCMD_0x06_LeftSkillOnEntity`); layout not re-read by me |
| `bot_use_potion` | `26 itemGuid(u32) arg(u32 = 0) unk(u32 = 0)` | `PlayerMsg.cpp` SCMD_0x26, the potion path. `20 itemGuid x y` is for scrolls, books and quest items and fails the x,y range check with zero coordinates, so it never consumes a belt potion |

## Level and skill facts (measured with the example bot)

| Fact | Value | Source |
| :-- | :-- | :-- |
| Player level id at join | 1 (Rogue Encampment) | `bot_level_id`, `bot_api.cpp` (`DRLGROOM_GetLevelIdFromRoom`, `D2Common/Dungeon/Dungeon.h:101`; ids `D2Headers/d2_enums.h:3499-3500`) |
| Attack (skill 0) town flag | 0 (not usable in town) | `bot_skill_town`, `bot_api.cpp` reading `D2SkillsTxt::InTown` (`D2Common/D2Common.h:7389`); gate at `D2Game/Skills/SkillsServer.cpp:3800-3806` |
| Level record | id `+0x1D0`, rect `+0x1C`, warps `+0x1E0`, next `+0x1AC` | `D2Common/Drlg/D2DrlgLevelStrc.h:69,79,83`; rect struct `D2DrlgCoordsStrc.h:20-23` |

## G0 reads (`bot_stats`, `bot_items`, `bot_skills`, `bot_monster_info`, `bot_dump_g0`)

Paths relative to the Redivivus `Source` directory. Offsets in the headers are 32-bit; this build uses 8-byte pointers, so fields are accessed by name, never by raw offset. Status: V = printed for the generated Barbarian and matches CharStats.txt, G = guess, not verified.

| Read | Engine field | Source | Status |
| :-- | :-- | :-- | :-- |
| mana, max mana | stats 8, 9, value `>> 8` | `D2Headers/d2_enums.h:14595-14596`, getter `D2Common/Stats/StatsEx.h:68` | V: 10/10 |
| gold, stash gold | stats 14, 15, no shift | `d2_enums.h:14601-14602` | V: gold 0 |
| unspent stat points, skill points | stats 4, 5 | `d2_enums.h:14591-14592` | V: 0 and 0 at level 1 (not exercised above 0) |
| base str, ene, dex, vit | `STATLIST_GetBaseStatValue(pStatsEx, 0..3, 0)` | `StatsEx.h:91` | V: 30, 10, 20, 25 |
| item list | `D2UnitStrc::pInventory` -> `INVENTORY_GetFirstItem` / `INVENTORY_GetNextItem` | `D2UnitStrc.h:157`, `D2InventoryStrc.h:38-55`, `Inventory/Inventory.h:210,295` | V: 8 items |
| item code | `ITEM_GetItemsTxt_szCode` (4 chars) | `Items/Items.h:455` | V: hax, buc, hp1 x4, tsc, isc |
| item location | anim mode: 0 container, 1 equipped, 2 belt | `D2UnitStrc.h:118-121`, `d2_enums.h:3100-3108` | V: weapons equipped, potions loc 2, scrolls loc 0 |
| item cell, belt column | `pPath.pStaticPath` -> `D2StaticPathStrc.nPosX/nPosY` (local mirror struct) | `D2UnitStrc.h:65-70`, `D2Common/D2Common.h:7680-7685` | V: belt cells (0..3,0), column = x; layout of rows above 0 is G |
| body location | `D2UnitDataItemStrc::eBodyLoc` | `D2Common/Unit.h:129` | V: hax 4, buc 5  |
| quantity | stat 70 | `d2_enums.h:14657` | G: stat absent on the starter scrolls, reported as 1 (matches count 1); tome value untested |
| durability percent | stats 72 / 73 | `d2_enums.h:14659-14660` | V: 100 on hax and buc; -1 when no durability |
| potion kind and tier, scrolls, tomes, belts | item code table in `classify` (`hp1..5`, `mp1..5`, `rvs`, `rvl`, `tsc`, `isc`, `tbk`, `ibk`, belt codes) | Misc.txt codes | V for hp1, tsc, isc; G for the rest |
| skills and hard levels | `pSkillsList->pFirstSkill`, `D2SkillStrc.pNext/pRecord/nLevel/nLevelBonus`, id = `D2SkillsTxt.skill` | `D2UnitStrc.h:85-92,164`, `D2Common/D2SkillStrc.h:23-40`, `D2SkillsTxt.h:21` | V: ids 0,1,2,3,4,5,217-220 at level 1 (class actions, no Bash 126 yet). Barbarian ids 126 Bash, 127 Sword Mastery, 130 Howl, 133 Double Swing, 137 Taunt from `d2_enums.h:5885-5896` are G until a point is spent |
| monster alignment, level | `D2MonStatsTxt.Align` (0x4C), unit level stat 12 | `D2MonStatsTxt.h:110`, `d2_enums.h:14599` | V for town NPCs: Align is 1 there, not 2 as the spec says (finding, see below); level 0 |
| monster never-count, flying, npc | `D2MonStatsTxt` bit flags | `D2MonStatsTxt.h:36-60` | V: npc 1 on town NPCs; others 0 (no hostile sample read) |
| special, unique | `D2UnitDataMonsterStrc::eMonsterType` bits 0x02 super unique, 0x08 unique | `D2Common/Unit.h:182-190` | G: no unique in town; champion bit 0x04 is from memory |
| support caster | class id list: 58-62, 278, 279, 645-647 | `d2_enums.h:3895-3899,4084-4085,4398-4400` | G: Blood Raven id not found in the enum, not included |
| immune to skill | stat 36 (physical resist) `>= 100` | `d2_enums.h:14615` | G: only valid for physical skills; elemental immunity not covered |
| flying in skill animation, burrowed spawning | not read | | missing: needs the monster anim mode table |

Finding (G0 log): hostile Fallen Align 0, town NPCs Align 1 (npc flag 1), two class-179 town units Align 2.



## More actions and reads (G1, G2)

Packet layouts read in `D2Game/Player/PlayerMsg.cpp` of the pinned commit (paths relative to `Source`). Status: V = seen working in a bot run, G = layout read, not exercised.

| Action | Packet | Source | Status |
| :-- | :-- | :-- | :-- |
| walk, attack, potion | as in the table above (`0x03`, `0x06`, `0x26`) | `PlayerMsg.cpp` | V (attack: kills; potion: not needed, life never fell under 80 in the runs) |
| select left skill | `3C (skillId \| 0x80000000) u32, owner 0xFFFFFFFF u32` | `PlayerMsg.cpp:3671-3693` (`SCMD_0x3C_SelectSkill`) | V for Attack (id 0); other skills G |
| spend skill point | `3B skillId u16` | `PlayerMsg.cpp:3622` | G, no unspent point in any run |
| spend stat point | `3A statId u8, extra u8` (low byte stat, high byte count - 1) | `PlayerMsg.cpp:3597-3610`; stat ids str 0, ene 1, dex 2, vit 3 | G |
| use scroll or tome | `20 itemGuid u32, x i32, y i32` with the player coordinates | `PlayerMsg.h:955`; with x = y = 0 no portal appears, with the player position it does | V (forced retreat test) |
| enter portal, talk to NPC | `13 unitType u32 (2 object, 1 monster) guid u32` | `PlayerMsg.cpp:2578` | V for the portal (town and back); NPC talk sent, healing not shown |
| cancel NPC dialog | `30 type u32 guid u32` | `PlayerMsg.cpp:3437` | sent, not verified |
| own state refresh | `4B type u32 (0 = player) guid u32` | `PlayerMsg.cpp:4078-4103` | V (log `[refresh]`, no disconnect) |
| quit game | `69` | `PlayerMsg.cpp` | V |

New reads in `bot_api`: `bot_objects(game, char, maxDist, out, cap)` (unit type 2 in the room list, class id = Objects.txt row; Town Portal is 59, seen after reading a scroll) and `bot_self_mode` (own anim mode: 7 and 8 are attack animations, seen in runs).


Skill ids (Skills.txt rows, checked in the game's Skills.txt): Attack 0, Bash 126, Sword Mastery 127, Howl 130, Double Swing 133, Taunt 137.




## Build and test notes

`bot_api.cpp` includes engine headers and must be compiled against the same Redivivus commit the library was built from (pinned in `third_party/redivivus`, see README). `scripts/build.sh` takes the compile flags from the library's own `ninja` rule, so nothing is hand-copied. Two bots on the same port at once fail to join: run them one after the other (the example bot takes `RD_PORT`).
Not implemented or not read: flying and burrowed monster states, repair price and vendor shopping, potion effect state, ping (0 on loopback), chests and pickup, ranged versus wall blocking.
Attack cadence tip: send a new attack command only after the previous one produced a swing (own mode 7 or 8, `bot_self_mode`) and that swing ended; resending mid-swing restarts it and the hit frame is never reached.

`bot_level_warps(game, char, levelId, xs, ys, cap)`: all warp points of a level, `sWarpCoordinates.nEntriesCount` entries from `anX/anY[0..n-1]` (same level chain walk and units as `bot_level_point(which=1)`). Returns the warp count (may exceed `cap`), -1 if the level is not found. `BotMonster.maxlife` (last field) is stat 7 (maxhp) >> 8, same shift as `life`.

`bot_skills` reports `bonus` as the engine's effective skill bonus (`D2Common::Skills::GetSkillBonus`: items such as the start-skill staff of a Sorceress or Necromancer (`item_singleskill`), shrines, all-skills), not the raw `nLevelBonus` field.
