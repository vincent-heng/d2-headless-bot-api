# Packet reference

Every client packet the engine handles (`D2Game/Player/PlayerMsg.cpp` and, for joining and leaving, `D2Game/Game/CCmd.cpp`, Redivivus at the pinned commit `d645118fd1ad`), the bot API function that sends it, its layout, what was checked in a run, and the example bots that send it. Declarations and argument rules are in [`src/bot_api.h`](../src/bot_api.h); the code is [`src/bot_actions.cpp`](../src/bot_actions.cpp).

How to read it:

- **Layout**: the bytes after the opcode, little endian. Sizes follow the network layer's framing table (`D2Net/Src/Server.cpp`); a packet of another size would desynchronise the stream, so `tests/unit_tests.cpp` checks every wrapper's bytes and size.
- **Status**: **Verified** means an example bot sent the packet and read the effect back with the API in a run (Barbarian level 1 save, seed 12345, `SPEED=7`; how is given after the colon). **Sent** means an example bot sent it, the server kept the connection and the game went on, but the effect was not readable, not reachable in the run, or not seen; the reason is given. Every row was also read in the engine source.
- **Return value**: 1 when the packet was handed to the sender, 0 when no sender is installed or an argument cannot be encoded (nothing is sent then). The server checks each packet (range, cursor, gold, ...) and silently ignores one it refuses: read the state to know what happened.

## Packets

| Packet | Function | Layout (bytes after the opcode, little endian) | Engine handler (`D2Game/Player/PlayerMsg.cpp` line) | Status | Example bots |
| :-- | :-- | :-- | :-- | :-- | :-- |
| 0x01 | `bot_walk_to` | `01 x:u16 y:u16` | `ReceiveWalkToLocation` (1739) | **Verified**: walked to a cell 8 cells away | movement |
| 0x02 | `bot_walk_to_unit` | `02 unitType:u32 guid:u32`, target within 50 cells | `ReceiveWalkToEntity` (1777) | **Verified**: reached Akara from 12+ cells | movement |
| 0x03 | `bot_move_to` | `03 x:u16 y:u16` | `ReceiveRunToLocation` (1792) | **Verified**: ran to a cell 10 cells away; also the example bot's walk | movement |
| 0x04 | `bot_run_to_unit` | `04 unitType:u32 guid:u32`, within 50 cells | `ReceiveRunToEntity` (1808) | **Verified**: reached Kashya from 12+ cells | movement |
| 0x05 | `bot_left_skill_at` | `05 x:u16 y:u16` | `ReceiveLeftSkillOnLocation` (1989) | **Verified**: the character swings at the cell (player mode 7..18) | skills |
| 0x06 | `bot_left_skill_on_unit`, `bot_attack_unit` (type 1) | `06 unitType:u32 guid:u32`; the server walks in range (approach 1) | `ReceiveLeftSkillOnEntity` (2011) | **Verified**: a spawned Fallen loses life or dies (attacks can miss: the check is soft) | skills |
| 0x07 | `bot_left_skill_on_unit_hold` | `07 unitType:u32 guid:u32`; shift held, no approach | `ReceiveLeftSkillOnEntityEx` (2035) | **Verified**: as 0x06 | skills |
| 0x08 | `bot_left_skill_at_repeat` | `08 x:u16 y:u16`; mouse held: range check, then 0x05 | `ReceiveLeftSkillOnLocationEx` (2059) | **Verified**: as 0x05 | skills |
| 0x09 | `bot_left_skill_on_unit_repeat` | `09 unitType:u32 guid:u32`; then 0x06 | `ReceiveCheckRangeThenLeftSkillOnEntity` (2080) | **Verified**: as 0x06 | skills |
| 0x0A | `bot_left_skill_on_unit_hold_repeat` | `0A unitType:u32 guid:u32`; then 0x07 | `ReceiveLeftSkillOnEntityEx3` (2101) | **Verified**: as 0x06 | skills |
| 0x0B | `bot_keepalive` | `0B`; size check only | `ReceiveKeepalive` (2122) | **Sent**: nothing to see by design | movement |
| 0x0C | `bot_right_skill_at` | `0C x:u16 y:u16` | `ReceiveRightSkillOnLocation` (2130) | **Verified**: as 0x05, right hand | skills |
| 0x0D | `bot_right_skill_on_unit` | `0D unitType:u32 guid:u32` | `ReceiveRightSkillOnEntity` (2152) | **Verified**: as 0x06, right hand | skills |
| 0x0E | `bot_right_skill_on_unit_hold` | `0E unitType:u32 guid:u32` | `ReceiveRightSkillOnEntityEx` (2175) | **Verified**: as 0x06 | skills |
| 0x0F | `bot_right_skill_at_repeat` | `0F x:u16 y:u16`; then 0x0C | `ReceiveRightSkillOnLocationEx` (2198) | **Verified**: as 0x05 | skills |
| 0x10 | `bot_right_skill_on_unit_repeat` | `10 unitType:u32 guid:u32`; then 0x0D | `ReceiveCheckRangeThenRightSkillOnEntity` (2219) | **Verified**: as 0x06 | skills |
| 0x11 | `bot_right_skill_on_unit_hold_repeat` | `11 unitType:u32 guid:u32`; then 0x0E | `ReceiveRightSkillOnEntityEx3` (2240) | **Verified**: as 0x06 | skills |
| 0x12 | `bot_stop_channel_skill` | `12`; clears the Inferno state | `ReceiveCancelChanneledSkill` (2261) | **Sent**: no channelled skill was active | skills |
| 0x13 | `bot_interact` | `13 unitType:u32 (< 6) guid:u32` | `ReceiveInteractWithEntity` (2582) | **Verified**: opens a spawned chest, the stash, waypoints and NPC sessions | cube_stash, merc, npc_dialog, trade, waypoint_respawn |
| 0x14 | `bot_overhead_message` | `14 00 lang:u8 message\0 \0 \0`, 4 to 0x113 bytes, message under 256 bytes | `ReceiveOverheadMessage` (2276) | **Sent**: hover text is not read by the API | social |
| 0x15 | `bot_chat` | `15 type:u8 (1) locale:u8 message\0 target\0 \0`; empty target: everyone, else a whisper | `ReceiveChatMessage` (2424) | **Verified**: the server echoes the line (server packet 0x26), for everyone and for a whisper | social |
| 0x16 | `bot_pickup_item`, `bot_pickup_item_to_cursor` | `16 unitType:u32 (4) guid:u32 param:u32` (0 bags, 1 cursor), 13 bytes | `ReceiveInteractWithEntityEx` (2600) | **Verified**: param 0: into the bags or the belt; param 1: onto the cursor | belt, cube_stash, inventory, merc, npc_dialog, trade |
| 0x17 | `bot_drop_cursor_item` | `17 item:u32` | `ReceiveDropItem` (2626) | **Verified**: the item is back on the ground | inventory, merc |
| 0x18 | `bot_item_to_grid` | `18 item:u32 x:i32 y:i32 page:u32` (0 backpack, 3 cube, 4 stash) | `ReceiveItemToInventory` (2656) | **Verified**: backpack, cube and stash pages | belt, cube_stash, inventory |
| 0x19 | `bot_item_to_cursor` | `19 item:u32`; refused when the cursor holds an item | `ReceivePickUpToCursor` (2732) | **Verified**: item on the cursor | cube_stash, inventory |
| 0x1A | `bot_equip` | `1A item:u32 bodyLoc:u32` (low byte used) | `ReceiveEquipItem` (2776) | **Verified**: helm and weapon worn | inventory |
| 0x1B | `bot_equip_remove_opposite` | `1B item:u32 bodyLoc:u32` (4 or 5; the other hand must hold an item) | `ReceiveEquipToSwapSlot` (2807), `ItemMode.cpp` `EquipItemToSwapBodyLoc` | **Sent**: sent with a two-handed staff and a shield; the staff was not worn in the run | inventory |
| 0x1C | `bot_unequip` | `1C bodyLoc:u16` | `ReceiveUnequipToCursor` (2835) | **Verified**: worn item on the cursor | inventory |
| 0x1D | `bot_swap_equipped` | `1D item:u32 bodyLoc:u32` | `ReceiveSwapBodyItem` (2865) | **Verified**: worn cap swapped with the cursor skull cap | inventory |
| 0x1E | `bot_double_swap_equipped` | `1E item:u32 bodyLoc:u32` (4 or 5) | `ReceiveEquipToWeaponSwap` (2911) | **Sent**: sent with a two-handed staff over weapon and shield; the staff was not worn in the run | inventory |
| 0x1F | `bot_swap_cursor_grid` | `1F cursorItem:u32 gridItem:u32 x:i32 y:i32` | `ReceiveSwapCursorAndGridItem` (2957) | **Verified**: cursor axe placed, grid axe on the cursor | inventory |
| 0x20 | `bot_use_item_at` | `20 item:u32 x:i32 y:i32`, within 50 cells: scrolls, tomes, the cube; with zero coordinates it does nothing, so it cannot drink a belt potion | `ReceiveUseItemAtLocation` (3016) | **Verified**: the tome of town portal opens a portal in Blood Moor | belt, cube_stash |
| 0x21 | `bot_stack_items` | `21 item:u32 into:u32` | `ReceiveMergeStackables` (3079) | **Verified**: key stacks merged | inventory |
| 0x23 | `bot_item_to_belt` | `23 item:u32 slot:u32` (row * 4 + column) | `ReceiveItemToBelt` (3134) | **Verified**: cursor potion into the belt | belt |
| 0x24 | `bot_belt_to_cursor` | `24 item:u32` | `ReceiveItemFromBelt` (3159) | **Verified**: belt potion on the cursor | belt |
| 0x25 | `bot_swap_belt_item` | `25 cursorItem:u32 beltItem:u32` | `ReceiveSwapBeltItem` (3192) | **Verified**: cursor and belt potions swapped | belt |
| 0x26 | `bot_use_potion`, `bot_use_potion_on_merc` | `26 item:u32 arg:i32 (non-zero: on the mercenary) unused:u32`, 13 bytes | `ReceiveUseItemAtPlayerCoords` (3223) | **Verified**: the potion is drunk; the mercenary variant is sent only (the potion was not seen used in the run) | belt, merc |
| 0x27 | `bot_use_item_on_item` | `27 target:u32 used:u32` (identify scroll or tome) | `ReceiveUseItemOnItem` (3048) | **Verified**: a magic item is identified (two packets: the first arms the scroll) | belt |
| 0x28 | `bot_socket_item` | `28 cursorItem:u32 target:u32` | `ReceiveSocketItem` (3271) | **Verified**: a flawed amethyst goes into a socketed club and is listed by `bot_item_extras` | cube_stash |
| 0x29 | `bot_scroll_to_book` | `29 scroll:u32 book:u32` | `ReceiveScrollIntoBook` (3308) | **Verified**: the tome counts one more scroll | belt |
| 0x2A | `bot_item_to_cube` | `2A cursorItem:u32 cube:u32` | `ReceiveItemToCube` (3338) | **Verified**: the gem is in the cube | cube_stash |
| 0x2F | `bot_npc_open` | `2F unused:u32 (1 sent) npc:u32`, within 10 cells | `ReceiveNpcInteract` (3413) | **Verified**: the server sends the NPC menu (server packet 0x27) | merc, npc_dialog, trade |
| 0x30 | `bot_npc_close` | `30 unused:u32 (1 sent) npc:u32` | `ReceiveNpcCancelDialog` (3452) | **Sent**: nothing readable | merc, npc_dialog, trade |
| 0x31 | `bot_npc_dialog` | `31 npc:u32 message:u16 pad:u16` | `ReceiveNpcGossip` (3477) | **Sent**: quest steps not checked | npc_dialog |
| 0x32 | `bot_buy_item` | `32 npc:u32 item:u32 flags:u32 cost:u32`; flags low 16 bits tab (0 store, 2 gamble), bit 31 belt fill; the server prices the item | `ReceiveNpcBuyConfirm` (3488) | **Verified**: bought, belt fill and gambled: the gold goes down. A level 1 character can hold 10000 gold in its bags; above that the server answers "cannot afford" | trade |
| 0x33 | `bot_sell_item` | `33 npc:u32 item:u32 mode:u16 pad:u16 price:u32 (ignored)` | `ReceiveNpcSell` (3504) | **Verified**: an axe sold: the gold goes up | trade |
| 0x34 | `bot_identify_all` | `34 npc:u32` | `ReceiveCainIdentify` (3528) | **Sent**: sent to Akara and refused (only Cain identifies; Cain is not in town at the start) | trade |
| 0x35 | `bot_repair` | `35 npc:u32 item:u32 u16 pad:u16 flags:u32` (bit 31: every item) | `ReceiveNpcRepair` (3517) | **Sent**: start items are not damaged: nothing to pay | trade |
| 0x36 | `bot_hire_merc` | `36 npc:u32 nameId:u16 pad:u16` | `ReceiveHireMerc` (3540) | **Verified**: with a character of level 8 or more, the mercenary is hired (`bot_merc`, `bot_pets`) | merc |
| 0x37 | `bot_identify_gamble` | `37 item:u32` (the item just gambled) | `ReceiveGambleConfirm` (3565) | **Verified**: the gambled item is identified | trade |
| 0x38 | `bot_npc_menu` | `38 menu:u32 npc:u32 item:u32`: menu at offset 1, NPC at offset 5 (the engine header names them the other way); 1 trade, 2 gamble, 3 hire, other values the item branch | `ReceiveNpcMenuSelect` (3587), `UseMenu` in `D2Game/Unit/SUNITNPC.cpp` | **Verified**: trade and gamble lists fill (bot_store_items, bot_gamble_items); the hire list fills (bot_merc_offers) | merc, trade |
| 0x3A | `bot_stat_points` | `3A stat:u8 count-1:u8` (stats 0..15, count 1..100) | `ReceiveAllocStatPoint` (3612) | **Verified**: vitality goes up by the count, with unspent points given by `bot_set_stat` | skills |
| 0x3B | `bot_skill_point` | `3B skill:u16` | `ReceiveAllocSkillPoint` (3637) | **Verified**: the skill is learned and the unspent points go down | skills |
| 0x3C | `bot_select_skill` | `3C skill:u32 (bit 31 left hand) owner:u32 (0xFFFFFFFF own skill, else the item)` | `ReceiveSelectSkill` (3686) | **Verified**: `bot_selected_skills` reads the skill | skills |
| 0x3D | `bot_activate_object` | `3D object:u32`, within 10 cells; door collision update | `ReceiveActivateObject` (3712) | **Sent**: no door in the run; sent on a spawned chest | npc_dialog |
| 0x3E | `bot_read_quest_item` | `3E item:u32`, within 10 cells | `ReceiveQuestItemPickup` (3729) | **Sent**: quest scroll read, effect not checked | npc_dialog |
| 0x3F | `bot_emote` | `3F emote:u16` (0x19..0x20) | `ReceivePlayEmote` (3799) | **Sent**: nothing readable | social |
| 0x40 | `bot_request_quest_status` | `40` | `ReceiveRefreshQuestData` (3815) | **Sent**: the quest log packet was not seen again in the run | npc_dialog |
| 0x41 | `bot_respawn` | `41`; only when dead | `ReceiveResurrect` (3827) | **Verified**: dead in Blood Moor, alive in town; the server takes it once the death animation is over (mode 17) | waypoint_respawn |
| 0x44 | `bot_staff_in_orifice` | `44 pad:u32 object:u32 staff:u32 mode:u16 pad:u16` (mode 3: staff checked on the cursor), 17 bytes | `ReceiveStaffInOrifice` (3933) | **Sent**: Act 2 only; sent without an orifice and refused | npc_dialog |
| 0x46 | `bot_merc_interact` | `46 merc:u32 target:u32 targetType:u32` (AI command 0xC) | `ReceiveNpcInteractMerc` (3993) | **Sent**: needs a mercenary | merc |
| 0x47 | `bot_merc_move` | `47 merc:u32 x:u16 pad:u16 y:u16 pad:u16`, within 50 cells (AI command 0xD) | `ReceiveCommandMercenary` (4015) | **Verified**: the mercenary moves (`bot_merc`) | merc |
| 0x48 | `bot_cutscene_done` | `48`; refused unless a cutscene is pending | `ReceiveCutsceneOver` (4034) | **Sent**: no cutscene pending: refused | npc_dialog |
| 0x49 | `bot_take_waypoint` | `49 waypoint:u32 level:u16 pad:u16` (level 0 closes the menu) | `ReceiveTakeWaypoint` (4049) | **Verified**: Cold Plains waypoint to the Rogue Encampment | waypoint_respawn |
| 0x4B | `bot_request_unit_update` | `4B unitType:u32 guid:u32` (own player: type 0) | `ReceiveForceUnitUpdate` (4093) | **Verified**: the server resends the player (server packet 0x15) | movement |
| 0x4C | `bot_transmogrify_item` | `4C item:u32` (0xFFFFFFFF: none) | `ReceiveTransmogrifyItem2` (4125) | **Sent**: no item | inventory |
| 0x4D | `bot_heard_welcome` | `4D npcClass:u16` | `ReceiveResetNpcIntroFlag` (4078) | **Sent**: nothing readable | npc_dialog |
| 0x4F | `bot_click_button` | `4F button:u16 high:u16 low:u16`: amount = high << 16 \| low; stash 18 close, 19 withdraw, 20 deposit; cube 23 close, 24 transmute; 2, 3, 4, 8 player trade | `ReceiveClickButton` (4144) | **Verified**: cube transmute (three chipped amethysts make a flawed one), stash deposit and withdraw | cube_stash |
| 0x50 | `bot_drop_gold` | `50 self:u32 amount:u32` | `ReceiveDropGold` (4156) | **Verified**: the gold goes down by the amount | inventory |
| 0x51 | `bot_set_hotkey` | `51 skill:u16 (bit 15 left hand) hotkey:u16 owner:u32` | `ReceiveSetHotkey` (4177) | **Verified**: `bot_hotkeys` reads the slot | skills |
| 0x53 | `bot_start_running` | `53` | `ReceiveStartRunning` (4208) | **Verified**: a walking character runs (mode 3) | movement |
| 0x54 | `bot_stop_running` | `54` | `ReceiveStopRunning` (4225) | **Verified**: a running character walks (mode 2, 6 in town) | movement |
| 0x58 | `bot_quest_seen` | `58 quest:u16` | `ReceiveMarkQuestDone` (4237) | **Sent**: nothing readable | npc_dialog |
| 0x59 | `bot_move_npc` | `59 unitType:u32 guid:u32 arg2:u32 arg3:u32`: AI arguments 2 and 3, named y and x in the engine (the wrapper sends y at offset 9, x at 13); NPC flags checked, within 50 cells | `ReceiveCommandNPC` (4256) | **Sent**: Warriv did not move in the run | npc_dialog |
| 0x5D | `bot_party_toggle` | `5D action:u8 on:u8 player:u32`, 7 bytes | `ReceivePartyScreenToggle` (3884) | **Sent**: needs a second player; refused | social |
| 0x5E | `bot_party_action` | `5E action:u8 player:u32`, 6 bytes | `ReceivePartyScreenAction` (3905) | **Sent**: needs a second player; refused | social |
| 0x5F | `bot_sync_position` | `5F x:u16 y:u16` | `ReceiveSyncPosition` (4408) | **Verified**: the server moved the character 20 cells | movement |
| 0x60 | `bot_weapon_swap` | `60` (expansion) | `ReceiveWeaponSwap` (4470) | **Verified**: the hands change (`bot_weapon_set`); ignored while a skill is current | inventory |
| 0x61 | `bot_merc_item` | `61 bodyLoc:u16` | `ReceiveMercEquipItem` (4700) | **Verified**: the mercenary wears the helm and gives it back; unidentified items are refused, and the packet is ignored while a skill is current | merc |
| 0x62 | `bot_revive_merc` | `62 npc:u32` (expansion) | `ReceiveResurrectMerc` (3550) | **Sent**: needs a dead mercenary. Sent for a living one, the engine does not refuse it and the mercenary is gone | merc |
| 0x63 | `bot_item_to_belt_auto` | `63 item:u32` | `ReceiveItemToBeltAuto` (4770) | **Verified**: backpack potion into the belt | belt |
| 0x68 | `bot_game_logon` | `68 hash:u32 gameId:u16 class:u8 version:u8 (0x0e) ... name@0x15`, 37 bytes | `D2Game/Game/CCmd.cpp` (connection setup, before `PlayerMsg`) | **Verified**: every scenario joins with it | (harness: every scenario) |
| 0x69 | `bot_leave_game` | `69`; the engine saves the character (`rd_character_save`) | `D2Game/Game/CCmd.cpp` | **Verified**: every scenario leaves with it; the engine saves the character | (harness: every scenario) |
| 0x6B | `bot_enter_game` | `6B`, once the character was delivered | `D2Game/Game/CCmd.cpp` | **Verified**: every scenario enters with it | (harness: every scenario) |

## Packets with no wrapper

| Packet | Handler | Why there is no wrapper |
| :-- | :-- | :-- |
| 0x22 | `ReceiveRemoveStackItem` | Dead in 1.14d: the handler returns at once |
| 0x2C, 0x2D, 0x39 | `ReceiveReturnBadParams`, `ReceiveReturnBadParams2`, `ReceiveReturnBadParams3` | Stubs that always refuse; 0x2C also has size 0 in the framing table, so sending it would break the stream |
| 0x2E | `ReceiveReturnOk` | Stub that does nothing |
| 0x42, 0x43 | `ReceiveStaffInOrifice1`, `ReceiveStaffInOrifice2` | Empty handlers that return at once; the working orifice packet is 0x44 (`bot_staff_in_orifice`) |
| 0x45 | `ReceiveChangeTp` | Always refused in 1.14d |
| 0x52 | `ReceiveUnknown1` | Always refused in 1.14d |
| 0x66 | `ReceiveWardenResponseReturnOk` | Anti-cheat answer of the official client; the handler ignores it, and a bot has no reason to send it |
| 0x67, 0x6A, 0x6C, 0x6D, 0x6E, 0x70 | Connection setup (`CCmd.cpp`) | Realm and keepalive packets of a real client; the in-process server does not need them for a bot join |
| 0x2B, 0x4A, 0x4E, 0x55..0x57, 0x5A..0x5C, 0x64, 0x65 | none | No handler: the dispatcher drops them |

## Coverage

`tests/packet_coverage.py` (run by `scripts/test.sh`) reads the opcode of every wrapper in `src/bot_actions.cpp` and fails when no example bot under `examples/scenarios/` calls it, or when the table below is not up to date (regenerate it with `python3 tests/packet_coverage.py --table`). A call through a shared helper of `examples/scenarios/common.h` counts for every bot that uses the helper. `tests/scenarios.sh` runs the bots and also fails when an opcode the API wraps was not sent in the runs.

<!-- coverage table: generated by tests/packet_coverage.py --table -->
| Packet | Function | Scenarios |
|---|---|---|
| 0x01 | `bot_walk_to` | merc, movement |
| 0x02 | `bot_walk_to_unit` | first_bot, movement |
| 0x03 | `bot_move_to` | movement, senses |
| 0x04 | `bot_run_to_unit` | movement |
| 0x05 | `bot_left_skill_at` | skills |
| 0x06 | `bot_attack_unit` | senses, skills |
| 0x06 | `bot_left_skill_on_unit` | skills |
| 0x07 | `bot_left_skill_on_unit_hold` | skills |
| 0x08 | `bot_left_skill_at_repeat` | skills |
| 0x09 | `bot_left_skill_on_unit_repeat` | skills |
| 0x0A | `bot_left_skill_on_unit_hold_repeat` | skills |
| 0x0B | `bot_keepalive` | movement |
| 0x0C | `bot_right_skill_at` | senses, skills |
| 0x0D | `bot_right_skill_on_unit` | senses, skills |
| 0x0E | `bot_right_skill_on_unit_hold` | skills |
| 0x0F | `bot_right_skill_at_repeat` | skills |
| 0x10 | `bot_right_skill_on_unit_repeat` | skills |
| 0x11 | `bot_right_skill_on_unit_hold_repeat` | skills |
| 0x12 | `bot_stop_channel_skill` | skills |
| 0x13 | `bot_interact` | cube_stash, first_bot, merc, npc_dialog, trade, waypoint_respawn, world |
| 0x14 | `bot_overhead_message` | social |
| 0x15 | `bot_chat` | first_bot, social |
| 0x16 | `bot_pickup_item` | belt, cube_stash, inventory, merc, npc_dialog, senses, trade |
| 0x16 | `bot_pickup_item_to_cursor` | belt, cube_stash, inventory, merc, npc_dialog, senses, trade |
| 0x17 | `bot_drop_cursor_item` | inventory, merc, senses |
| 0x18 | `bot_item_to_grid` | belt, cube_stash, inventory |
| 0x19 | `bot_item_to_cursor` | cube_stash, inventory |
| 0x1A | `bot_equip` | inventory |
| 0x1B | `bot_equip_remove_opposite` | inventory |
| 0x1C | `bot_unequip` | inventory |
| 0x1D | `bot_swap_equipped` | inventory, senses |
| 0x1E | `bot_double_swap_equipped` | inventory |
| 0x1F | `bot_swap_cursor_grid` | inventory |
| 0x20 | `bot_use_item_at` | belt, cube_stash, senses |
| 0x21 | `bot_stack_items` | inventory |
| 0x23 | `bot_item_to_belt` | belt |
| 0x24 | `bot_belt_to_cursor` | belt |
| 0x25 | `bot_swap_belt_item` | belt |
| 0x26 | `bot_use_potion` | belt |
| 0x26 | `bot_use_potion_on_merc` | merc |
| 0x27 | `bot_use_item_on_item` | belt |
| 0x28 | `bot_socket_item` | cube_stash |
| 0x29 | `bot_scroll_to_book` | belt |
| 0x2A | `bot_item_to_cube` | cube_stash |
| 0x2F | `bot_npc_open` | first_bot, merc, npc_dialog, trade |
| 0x30 | `bot_npc_close` | first_bot, merc, npc_dialog, trade, world |
| 0x31 | `bot_npc_dialog` | npc_dialog |
| 0x32 | `bot_buy_item` | first_bot, trade |
| 0x33 | `bot_sell_item` | trade |
| 0x34 | `bot_identify_all` | trade |
| 0x35 | `bot_repair` | trade |
| 0x36 | `bot_hire_merc` | merc |
| 0x37 | `bot_identify_gamble` | trade |
| 0x38 | `bot_npc_menu` | first_bot, merc, trade |
| 0x3A | `bot_stat_points` | senses, skills |
| 0x3B | `bot_skill_point` | senses, skills |
| 0x3C | `bot_select_skill` | senses, skills |
| 0x3D | `bot_activate_object` | npc_dialog |
| 0x3E | `bot_read_quest_item` | npc_dialog |
| 0x3F | `bot_emote` | social |
| 0x40 | `bot_request_quest_status` | npc_dialog |
| 0x41 | `bot_respawn` | waypoint_respawn, world |
| 0x44 | `bot_staff_in_orifice` | npc_dialog |
| 0x46 | `bot_merc_interact` | merc |
| 0x47 | `bot_merc_move` | merc |
| 0x48 | `bot_cutscene_done` | npc_dialog |
| 0x49 | `bot_take_waypoint` | waypoint_respawn |
| 0x4B | `bot_request_unit_update` | movement |
| 0x4C | `bot_transmogrify_item` | inventory |
| 0x4D | `bot_heard_welcome` | npc_dialog |
| 0x4F | `bot_click_button` | cube_stash |
| 0x50 | `bot_drop_gold` | inventory |
| 0x51 | `bot_set_hotkey` | senses, skills |
| 0x53 | `bot_start_running` | movement |
| 0x54 | `bot_stop_running` | movement |
| 0x58 | `bot_quest_seen` | npc_dialog |
| 0x59 | `bot_move_npc` | npc_dialog |
| 0x5D | `bot_party_toggle` | social |
| 0x5E | `bot_party_action` | social |
| 0x5F | `bot_sync_position` | movement |
| 0x60 | `bot_weapon_swap` | inventory, senses |
| 0x61 | `bot_merc_item` | merc |
| 0x62 | `bot_revive_merc` | merc |
| 0x63 | `bot_item_to_belt_auto` | belt |
| 0x68 | `bot_game_logon` | (harness: every scenario) |
| 0x69 | `bot_leave_game` | (harness: every scenario) |
| 0x6B | `bot_enter_game` | (harness: every scenario) |
<!-- end of coverage table -->
