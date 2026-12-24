# API notes: engine sources and packet layouts

Where each read and action of [`src/bot_api.h`](../src/bot_api.h) comes from. Engine paths are relative to the `Source` folder of Redivivus at the pinned commit `d645118fd1ad`. Struct offsets in the engine headers are those of the original 32-bit build; this build uses 8-byte pointers, so the API reads fields by name, never by raw offset.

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
| Unspent stat and skill points | 4, 5 | Verified: given with `bot_set_stat`, spent with `0x3A` and `0x3B` |
| Base strength, energy, dexterity, vitality | `STATLIST_GetBaseStatValue(pStatsEx, 0..3, 0)` | Verified: 30, 10, 20, 25 for the Barbarian |
| Durability, max durability | 72, 73 | Verified: 100% on the starting weapon and shield, -1 without durability |
| Quantity | 70 | Guess: absent on the starting scrolls (reported as 1); tomes not tested |
| Physical resist | 36 (`>= 100` = physically immune) | Layout read |
| Player resists (`bot_self_resists`) | 39 fire, 43 cold, 41 lightning, 45 poison, raw (no difficulty penalty) | Verified: 0 for a level 1 character (`world`); a non-zero value was not checked |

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
| Ground items | Unit type 4 in the room lists, animation mode 3 `Ground` (`d2_enums.h:3100-3108`), position from the static path | Verified by `BOT_STAGE=L`: the dropped items are listed with their code and quality |
| Item name | Unique: `D2UniqueItemsTxt::wNameStr` at `D2UnitDataItemStrc::nFileIndex`; set: `D2SetItemsTxt::stringId`; rare and crafted: `TXT_RareAffixes_GetLine` of `wRarePrefix` and `wRareSuffix`, `wNameStrId`; magic: `TXT_magicaffixes_GetLine` of `wMagicPrefix[0]` and `wMagicSuffix[0]`, `wNameStr`; else `D2ItemsTxt::wNameStr` through `GetLocaleString` | Verified by `BOT_STAGE=L` and `K`: names such as `Light Healing Potion`, `Superior Club`, `Glimmering Short Staff of Energy`, `Eagle Coat` (rare). Unique and set names were not seen in a run |
| Item quality | `D2UnitDataItemStrc::eQuality` (`D2Common/D2Common.h:7953`), values from `d2_enums.h:3236-3245` | Verified by `BOT_STAGE=L`: qualities 2 (normal), 3 (superior), 4 (magic), 6 (rare) and 8 (crafted) read on the ground and again in the bags. 1 (low), 5 (set) and 7 (unique) were never seen: the character is level 1, and the engine rolled another quality for them |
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

## Whole-level map

`src/bot_map.cpp`. Written from the engine source, then used in every game of the campaign bots (hundreds of games, all five acts). They ([`CAMPAIGN.md`](CAMPAIGN.md)) walk on what these reads return and log it, and `BOT_MAP=0` makes them do without `bot_level_map`.

| Read | Engine source | Status |
| :-- | :-- | :-- |
| `bot_level_info` | `D2LevelsTxt::Waypoint`, `MonLvlEx[0]` (`D2Common/Skills/Skills.h`), row from `LevelsGetLine` (`D2Common/DataTbls/LvlTbls.cpp:320`) | Seen: waypoints found and used in all five acts. That 255 means "no waypoint" is still a Guess |
| Level layout before a visit | A level in the act's list (`D2DrlgStrc::pLevel`) without rooms is laid out with `InitLevel` (`D2Common/Drlg/Drlg.cpp:572`), as the engine does for the far side of a warp (`D2Common/Drlg/DrlgRoom.cpp:1220`) | Seen in the campaign runs |
| `bot_level_rect` | `D2DrlgLevelStrc::sCoordinatesAndSize`, tiles, times 5 | Seen in the campaign runs |
| `bot_level_map` | A room with no `D2RoomStrc` is built with `InitRoomEx` (`D2Common/Drlg/Activate.cpp:417`), read like `bot_collision`, then freed with `DrlgRoomRemoveRoomFromAct` when `DrlgRoomTestRoomCanUntile` allows it, as `FreeIdleRooms` does (`D2Game/Game/Server.cpp:1057`). Freed before `sInitNewRooms` (`Server.cpp:1013`) it stays unpopulated: `FreeDrlgRoomEx` keeps `eFlags & 1` (`D2Common/Drlg/DrlgRoom.cpp:455`), which is what decides whether the room still has to be populated | Seen: the bots walk on these maps. That a room freed this way stays unpopulated is a Layout read, not checked in the runs |
| `bot_level_exits` | Room flag bit `4 + slot` marks the room of a Vis slot (`FindRoomExWithWarpSlotInline`, `D2Common/Drlg/DrlgWarp.cpp:139`); destination from `GetVisArrayFromLevelId` (`DrlgRoom.cpp:1098`); warp id -1 = walk through (`GetWarpDestinationFromArray`, `DrlgWarp.cpp:80`). A border flags most rooms of the level, so it is listed once | Seen in the campaign runs |
| `bot_level_waypoint` | Room flags `0x30000` (`HasWaypoint`, `DrlgRoom.cpp:862`). `sInitLevelWarpCoordinates` (`Drlg.cpp:525`) records waypoint rooms too, so `bot_level_warps` can list a point that is a waypoint and not a warp | Seen in the campaign runs |
| `bot_level_presets` | `D2RoomExStrc::pPresetUnit`, `D2PresetUnitStrc` (`D2Common/Drlg/Preset.h:316`), positions relative to the room. Read without `GetPresetUnits` (`DrlgRoom.cpp:1065`), which marks the units as taken | Seen in the campaign runs |
| `bot_staff_tomb` | `GetHoradricStaffTombLevelId(pGame->pAct[1])` (`D2Common/Dungeon/Dungeon.cpp:1454`) | Seen in the campaign runs |
| `bot_object_is_waypoint`, `bot_object_is_door` | `D2ObjectsTxt::OperateFn` 23, `IsDoor` (`D2Common/DataTbls/ObjectTbls.h:79,141`) | Seen in the campaign runs |

## Campaign bots

What `examples/campaign/` knows about the game beyond the API. "Seen" means that a quest or a trip that depends on it worked in the campaign runs. Quest files are in `D2Game/Quests/`.

| Fact | Source | Status |
| :-- | :-- | :-- |
| NPC class ids, boss class ids (`ids.h`) | `eD2MonsterClassId` (`D2Headers/d2_enums.h`) | Seen for the ones the quests need; Layout read for the others |
| Level ids, skill ids of the class files | the engine's level enum, `eD2Skills` (`D2Headers/d2_enums.h`) | Seen |
| Links between levels (`plan.cpp`), object class ids, quest item codes | an earlier bot | Seen |
| Prerequisites and rows of the skills | general game knowledge; the row is read at run time (`bot_skill_desc`) | Seen for the skills the bots put points in; Guess for the others |
| Dialogue lines, Act 1: Akara 76, 97, 112, 118; Kashya 81, 92; Charsi 163; Warriv 183 | `A1Q1.cpp:159`, `A1Q4.cpp:193-220`, `A1Q2.cpp:145-152`, `A1Q3.cpp:127`, `A1Q6.cpp:169` | Layout read; the quests of the act were completed with these lines, but no line was checked on its own |
| Act 2: Atma 304, 334; Drognan 373 and Jerhyn 377 (palace); Tyrael 302, Jerhyn 442, Meshif 450 after Duriel | `A2Q1.cpp:153-160`, `A2Q4.cpp:254-260`, `A2Q6.cpp:442-508` | Layout read; the quests of the act were completed with these lines, but no line was checked on its own |
| Act 3: Alkor 549, 564; Hratli 571, Ormus 587 and 593, Asheara 589 | `A3Q1.cpp:469-477`, `A3Q3.cpp:455-557` | Layout read; the quests of the act were completed with these lines, but no line was checked on its own |
| Act 4: Tyrael 676; Cain 679, 680 | `A4Q1.cpp:157`, `A4Q3.cpp:434-447` | Layout read; the quests of the act were completed with these lines, but no line was checked on its own |
| Act 5: Larzuk 20090; Qual-Kehk 20096, 20110; Malah 20116, 20127, 20132; Anya 20136, 20137, 20148 | `A5Q1.cpp:170`, `A5Q2.cpp:138-145`, `A5Q3.cpp:526-605`, `A5Q4.cpp:230-237` | Layout read; the quests of the act were completed with these lines, but no line was checked on its own |
| Horazon's Journal: line 396 reported next to the journal opens the portal to the Canyon | `A2Q4.cpp:235` | Seen |
| Ancients: line 20002 reported at the altar wakes them | `A5Q5.cpp:363` | Seen |
| Changing act: entry 0 of the NPC's menu, once the quest is Completed (Warriv, Meshif, Tyrael); the portal behind Mephisto for Act 4 | `SUNITNPC.cpp` (`UseMenu`), `A2Q6.cpp:428-545` | Seen |
| Orifice: operate it, then packet `0x44` with the staff on the cursor; the staff quest is then Completed and a later game rebuilds the portal | `A2Q6.cpp:897-900,1215` | Seen |
| Compelling Orb: hit with Khalim's Will (`qf2`) in hand | `A3Q5.cpp:785` | Seen |
| Hellforge: soulstone first, then blows with the hammer | `A4Q3.cpp:168` | Seen |
| Five Cairn Stones in an order drawn per game; a wrong one changes nothing | an earlier bot | Seen |
| Baal's waves start when nothing hostile is left near the throne | an earlier bot | Seen |
| Lever of the Kurast Sewers: object class 367, opens the stairs to level 2 | `OperateFuncPullSewerLever`, `Objects.txt` OperateFn 45 | Seen |
| Gidbinn: operating the altar brings a unique pack some seconds later; the blade drops from its chief, monster class 407 | `A3Q3.cpp` | Seen |
| Mephisto's red portal stands only in the game he died in: the bot takes it at once | runs | Seen |
| Harrogath's gate: object class 449, shut in every new game, opened with `0x13`; `Objects.txt` does not mark it as a door | runs | Seen |
| Town folk of an act do not answer in the game that travelled to it; they do in the next one | runs | Seen, cause unknown |
| In Act 3 a pocket of a jungle level can open to the rest of it only through the level before | runs | Seen |
| A weapon at 0 durability blocks the skills that need it (`BotSkill.weaponBlocked`) | runs | Seen |
| Diablo comes when all five seals are open and the three seal bosses are dead | `A4Q2.cpp` (`nSealBossKillCount`) | Seen |
| Objects can have new ids after the player left the level and came back | runs | Seen with the seals of the Chaos Sanctuary |
| Prisoners of act 5: each cage has two door monsters (class 434) on one spot. The death of a door records every prisoner within 15 cells, without looking whether he is recorded already, in a list of 15 without a bounds check | `A5Q2.cpp:437-447`, `D2QuestDataStrc.h:690` | The two doors, and a quest that cannot be finished once both fell: Seen. The unchecked list: Layout read. That it causes the crashes seen in this level: Guess |
| The prisoners count as free once their portal is open, and they open it only with a player nearby | runs | Seen |
| `save_character` is not called on leaving when the character did not change | runs | Seen |

## States, missiles, pets, players and what is in hand

`src/bot_ext.cpp`. The runs are those of the `senses` example bot (Barbarian) unless a row says otherwise.

| Read | Engine source | Status |
| :-- | :-- | :-- |
| `bot_unit_states`, `bot_has_state` | `StatsGetState` answers for players, monsters and missiles only (`D2Common/DataTbls/ItemStats.cpp:29`); time left from `GetStatsByState` and `GetExpireFrame` (`D2Common/Stats/StatsEx.h:67`) minus the game frame | Verified: no Shout state before the cast, the state with time left after it. Other states are read the same way, not each checked |
| `BotMonster.corpse` | The tests the corpse skills make on their target: `IsSelectableCorpse`, `D2CheckIfCorpseIsConsumable`, `IsCorpseValidForRevive` (`D2Common/Skills/Skills.h:1360-1364`), used by `D2Game/Skills/SkillBar.cpp` (Find Potion, Find Item) and `SkillNec.cpp` (raise, Corpse Explosion, Revive: a monster with a walk velocity). A used body has the state `corpse_noselect` or `corpse_nodraw` | Verified: 0 on a live Fallen, all three bits on its body, 0 after Find Item with the `corpse_noselect` state. Raising a body that reads raisable was not tried |
| `bot_missiles` | Unit type 3 in the room lists; `D2DynamicPathStrc::tTargetCoord` (`D2Common/D2Common.h:1380`, offset `0x10`, before any pointer); owner `GetOwnerUnit` (`D2Game/Unit/SUnit.h:69`); skill and level `Missile::GetSkillId`, `GetLevel` (`D2Common/Units/Missile.h`) | Verified: a thrown javelin is listed with class, skill 2 and level 1. The remaining lifetime reads 0 and is not exposed |
| `bot_pets` | `PetsForEach` and `GetOwnersPetType` (`D2Game/Player/PlayerPets.h:87,93`) for each client of the game | Verified: empty without a mercenary; the hired mercenary with its owner and pet type 7 (`merc`). Summons Layout read |
| `bot_players` | The client list of the game (`D2Client/D2ClientStrc.h`), stats and position of each unit, party from `GetPartyIdFromUnit` (`D2Game/Unit/Party.h:71`) | Verified for the character alone. A second player and a party were not run |
| `bot_selected_skills` | `pSkillsList->pLeftSkill`, `pRightSkill`, owner `D2SkillStrc::nOwnerGUID` (`D2Common/D2SkillStrc.h:37`) | Verified: Shout on the right button. A skill of an item was not checked |
| `bot_hotkeys` | `D2ClientStrc::pHotKeys[16]` (`D2Client/D2ClientStrc.h:134`), written by the `0x51` handler (`D2Game/Game/Clients.cpp`, `SetGotkeyInfo`) | Verified: the slot set by the bot |
| `bot_weapon_set` | `D2ClientStrc::bWeaponSwap` (`D2ClientStrc.h:135`), toggled by `D2Game/Items/ItemMode.cpp` on a swap | Verified: 0, then 1 after `0x60`, then 0 |
| `bot_item_charges` | Stat 204 `item_charged_skill` through `GetItemStatBonusValues` (`D2Common/Stats/StatsEx.h:107`): layer is skill << 6 and level, value is charges and maximum | Verified on a magic wand: skill 93, level 1, 65 of 67 |
| `bot_object_info`: shrine | `GetShrineTxtRecordFromObject` (`D2Common/Units/Units.h:91`), `D2ShrinesTxt::nCode` (`D2Common/DataTbls/ObjectTbls.h:39`). The `BotShrine` names follow the codes of Shrines.txt | Verified for one spawned shrine (code 2, health). The other codes are Layout read |
| `bot_object_info`: portal | `D2UnitDataObjectStrc::nShrineId` (`D2Common/D2Common.h:4177`) holds the destination level of a portal; read as the byte after the Objects.txt line pointer | Verified: a town portal reads level 1. The red portal (class 60) was not met |

Test helpers: `bot_set_stat` writes `SetUnitStat` (verified: level, points, strength, mana; the next experience gain recomputes the level), `bot_identify_item` sets the identified item flag `0x10` (verified: the mercenary then takes the helm), `bot_remove_ground_item` removes the unit as `bot_remove_object` does (verified on dropped wands).

Behaviour of the engine seen while testing:

- `0x60` (`ReceiveWeaponSwap`, `D2Game/Player/PlayerMsg.cpp:4470`), `0x61` (`ReceiveMercEquipItem`, line 4700) and `0x5F` do nothing while the character has a current skill.
- `0x62` (`ResurrectMerc`, `D2Game/Unit/SUNITNPC.cpp:2452`) does not check that the mercenary is dead. Sent for a living one, the mercenary was gone afterwards.

## Actions (client packets)

Every client packet has its row in [`PACKETS.md`](PACKETS.md): the wrapper, the layout read in `D2Game/Player/PlayerMsg.cpp`, the handler, what was verified in a run, and the example bots that send it. Two facts from the runs that are not about one packet:

- Leaving and joining: `bot_leave_game` (`0x69`), then `rd_game_close` and a new `rd_game_create`; the engine calls `save_character` on leave (`rd_character_save`, the whole `.d2s`) and `load_character` on the next join (`server.h`). Verified by `BOT_STAGE=R`: experience 264 after game 1 is the experience at the start of game 2, the level-up of game 2 is saved, and the fresh game starts in town with new monsters.
- Item pickup (`0x16`) was verified by `BOT_STAGE=L` (8 of 8 dropped items picked up with the same GUID and quality) and `BOT_STAGE=K` (items and gold piles from killed monsters).

## World changes (not client packets)

These functions call the engine on the server thread, with the game locked, like the reads. A real client cannot do any of this, so they are for scenarios, mods and tests. Each row is exercised by `BOT_STAGE=M` (`scripts/run_example.sh`, part of `tests/smoke.sh`), which calls the function and checks the result with the reads; the check is given in the row. Run it with `BOT_STAGE=M scripts/run_example.sh Sorceress 12345`.

| Function | Engine source | Status |
| :-- | :-- | :-- |
| `bot_teleport` | `D2Game/Unit/SUnit.h:156` `SUNIT_RelocateUnit(game, unit, nullptr, x, y, 0, 0)`, the call of the Teleport skill (`D2Game/Skills/SkillSor.cpp:944`). With `bFindFreeSpace` 0 the engine looks for the nearest free cell, so a blocked target lands next to it | Verified: the character moves 15 or more units to a free cell found with `bot_collision`. A teleport can cross into the next level (seen from town to Blood Moor), because the room is found from the coordinates. Negative coordinates are refused |
| `bot_warp_to_level` | `D2Game/Game/Level.h:41` `InitLevel(game, unit, level, mask)`, the call of `TakeWaypoint` (`D2Game/Objects/ObjectsMode.cpp:2949`); mask `0xd` for a town, else 0. Same act: `SUNIT_RelocateUnit` to `Dungeon::SpawnUnit` (`D2Game/Game/Level.cpp:507-513`). Another act: `CLIENT_WarpToAct`, which waits for the client | Verified between the town and Blood Moor, both ways: the level id read with `bot_level_id` changes and the position moves 5 or more units. Refused (and checked unchanged) for level 0, level 999 and a level of another act. Cross-act warps are refused on purpose: they are not exercised |
| `bot_level_act`, `bot_level_is_town` | The act table of `Levels.txt`: first levels 1, 40, 75, 103 and 109, 137 rows | Unit tests for every act boundary. Not compared with the engine's `GetActNoFromLevelNumber` |
| `bot_spawn_object` | `D2Game/Unit/SUnit.h:166` `SpawnUnitByType(game, room, UNIT_OBJECT, class, x, y, 0, 0)`, used for every preset object (`SUnit.cpp:2362-2369`). Rows 573 and above are random-object generators (`Objects.cpp:425`), and the engine halts on a class it does not know, so they are refused | Verified for `BOT_OBJECT_CHEST` (row 5, from the random chest list of `Objects.cpp:368-371`): the chest shows up in `bot_objects` with that class id. Other rows are not tested; the chest is not opened, so what it drops is not checked |
| `bot_remove_object`, `bot_remove_monster` | `Dungeon::AllocDrlgDelete` (room bookkeeping for clients that arrive later), then `Server::RemoveObjects` (`D2Game/Game/Server.cpp:1678`): tells the connected clients and calls `FreeServerUnit`, the pattern of the portal removal (`ObjectsMode.cpp:2790-2794`) | Verified: the chest and a spawned monster leave the reads, and a second call returns 0. Packets seen by a client are not checked. GUIDs are numbered per unit type, so an object and a monster can share one |
| `bot_set_vitals` | `STATLIST_SetUnitStat` on `UNITSTAT_life` and `UNITSTAT_mana`, fixed point with 8 fractional bits, as the shrine refill (`ObjectsMode.cpp:2974-2978`) | Verified: life 1 and mana 0 read back, then a request above the maximum is clamped to `maxlife` and `maxmana` |
| `bot_drop_item` | `Drop::ITEM_RewardItemToDrop` (`D2Game/Items/Items/Drop.h:149`), as the quest chest reward calls it (`ObjectsMode.cpp:2258`); a gold pile is removed and rolled again | Verified by `BOT_STAGE=L`: 8 requests gave 8 items next to the character, qualities 2, 3, 4, 6 and 8 among them. The requested quality is not always the one made (level 1: no set or unique) |
| `bot_drop_item_code` | `D2Game/Skills/SkillsServer.h:217` `DropItemByCode(game, unit, code, quality)`, the drop of the Find Potion skill (`Skills/SkillBar.cpp:217`): the code becomes a class id (`ItemsConvertItemCodeToItemClassId`, -1 for an unknown code) and the item is created on the nearest free cell at the player's level | Verified by the example bots in `examples/scenarios/`: every code they use (`hax`, `cap`, `skp`, `sst`, `key`, `hp1`, `mp1`, `tbk`, `tsc`, `isc`, `box`, `gcv`, `bks`) drops an item they then pick up |
| `bot_set_stat` | `STATLIST_SetUnitStat` | See above |
| `bot_set_gold` | `STATLIST_SetUnitStat` on `UNITSTAT_gold` | Verified: `bot_stats` reads 1234 back. The engine's gold limit (level times 10000) is not enforced, only 0 to 990000 |

## Not covered

Hover text (overhead messages, the labels under the mouse), the chat of other players, the party screen and trade windows between players are not read by the API. Chat lines do reach the client as server packets.
