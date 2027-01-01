# Changelog

## Unreleased

First public version.

- `BotStats.strTotal`, `dexTotal`, `vitTotal` and `eneTotal`: the attributes with the bonuses of items and other effects. `str`, `dex`, `vit` and `ene` stay the base values.
- Replays: an area can be told as known (`Replay::setKnown`) and carry fixed places (`Replay::addPlace`); the viewer draws it whole, with a button to see the whole map, and never draws two acts on top of each other.
- Replay viewer: `t=<seconds>` with `at=<episode>` opens the replay at that moment of the game.

- `bot_merc_extras`: the crafting facts of the items the mercenary wears, among them the runeword each forms.
- Unit states: `bot_unit_states` and `bot_has_state` (shouts, auras, curses, freezing, shrine boosts), `BOT_STATE_*`.
- `BotMonster.corpse`: whether a body can still be searched, raised or revived.
- `bot_missiles`, `bot_pets`, `bot_players`, `bot_selected_skills`, `bot_hotkeys`, `bot_weapon_set`, `bot_item_charges`, `bot_object_info` (`BotShrine`, destination of a portal).
- Test helpers: `bot_set_stat`, `bot_identify_item`, `bot_remove_ground_item`.
- Two more example bots, `senses` and `world`. Together the examples call every function of the header, and a test fails when one is not called.
- `docs/API.md`: every read and helper by theme.
- Documented: `0x60` and `0x61` are ignored while a skill is current; `0x62` sent for a living mercenary takes it away.
- Replay viewer: rares, sets, uniques, crafted items and runes are key moments, in their own color in the journal, and their name shows on the map when picked up. Magic items are no longer key moments.
- `BotMonster.superUnique` and `bot_super_unique_name`: which super unique a monster is, and its name.
- `BotItem.chargeSkill`, `chargeLevel`, `charges` and `chargesMax`: the first charged skill of an identified item, also on items for sale.
- `bot_skill_delayed`: whether the delay of the last spell still runs.
- `BotItem.slot` of Paladin shields and Necromancer heads is the shield hand; it was 0, so they never looked wearable.
- `bot_shot_clear`: whether a missile flies between two points. Water and lava stop a player but not a missile.
- `bot_skills` leaves out the charges of items: a shield with charges of Fire Bolt looked like points in Fire Bolt.
- `bot_unlock_ladder_recipes`: the cube recipes reserved to the ladder work in every game too.
- `BotItem.reqStr` and `reqDex` follow the "Requirements" bonus and the ethereal mark of the item.
- `bot_unlock_server_runewords`: the runewords reserved to online games form in single player games too.
- `BotGroundItem.gear.sellValue`: the vendor's price of an item on the ground, to pick up what is worth selling.
- Replay viewer, live games: normal speed a few seconds behind the game instead of a fast forward and a stop at every refresh. New `?feed=`: the game comes in small parts as it is played, older games are loaded when needed. `Replay::takeTail` makes the parts (`docs/REPLAY_FORMAT.md`, "Live tail").
- Campaign bots (`examples/campaign/`, `scripts/run_campaign.sh`, `docs/CAMPAIGN.md`): one bot per class, written to play the whole of Normal difficulty from the level 1 saves, resumable after every game. All seven classes went from level 1 to Baal on commit `b353ddb`, the Druid and the Necromancer with one restart from their save after an engine crash. On `42c2d65` six of the seven did, without a crash.
- `SPEED=max` in `scripts/run_campaign.sh`: no frame limit and 250 ms of computing at a stretch, 120 to 195 times real time with seven bots side by side (`docs/SPEED.md`).
- Whole-level map reads (`src/bot_map.cpp`): `bot_level_info`, `bot_level_rect`, `bot_level_map`, `bot_level_exits`, `bot_level_waypoint`, `bot_level_presets`, `bot_staff_tomb`, `bot_object_is_waypoint`, `bot_object_is_door`. They read the layout of a level before the player has walked it. Exercised by the campaign bots (`docs/API_NOTES.md`). `BotStoreItem.gear` gives the equipment reads of what a vendor sells.
- Fixed: `bot_cube_recipes` returned no recipe on the real tables. It took the number of input items ("r01,qty=3" is 3) for the number of input fields. Rune and gem upgrades, with their gem, are now listed.
- Fixed: stat reads returned the unit's own points only. Magic properties of every item read as zero, and life, mana and resists left the equipment out. They now include every attached stat list; the properties of an unidentified item stay unknown.
- `BotItem.slot` is 4 for bows, crossbows, javelins and thrown weapons too, told apart by the new `BotItem.wclass`. More magic properties in `BotAffix`.
- Replay viewer rebuilt (`viewer/`): parchment map in the style of a Diablo II automap (ink walls, terrain wash, door, arrival, waypoint and stairs marks, area banner, legend), journal with filters, speed buttons, chapter marks, pan and zoom, keyboard shortcuts. A page that serves it can pass `?src=` (same origin), `live=1` (poll and follow the end without ever moving the playhead), `at=` and `token=`. `replay_core.js` (clock, live refresh, map discovery, wording) is tested in node.
- Actions: one wrapper for every client packet the 1.14d engine handles, 87 functions for 84 packets (joining and leaving, movement, every skill packet, stat and skill points, hotkeys, NPC dialogue and quests, trade, repair, gambling, mercenary, cursor, bags, equipment, belt, cube, stash, waypoints, respawn, chat, party). Each returns 0 when an argument cannot be encoded. `docs/PACKETS.md` gives the layout, the engine handler, what was verified in a run, and the nine handlers left without a wrapper with the reason.
- Fixed: `bot_merc_items` left `BotItem.name` empty.
- `bot_warp_dest`: the level a staircase in view leads to, the name the game shows under the mouse.
- `bot_true_tomb`: the tomb of Tal Rasha whose symbol the quest log shows, once the Summoner is dead (0 before).
- `bot_drop_item_code`: drop an item of a given code and quality at the player's feet (engine `DropItemByCode`), for tests and scenarios.
- Ten example bots in `examples/scenarios/` on a small harness (`examples/scenario.h`), one per theme, that together send every wrapped packet and check its effect; `scripts/run_scenario.sh` runs one, `tests/scenarios.sh` runs them all and checks that every wrapped packet was sent. `first_bot` is the bot of the new tutorial `docs/FIRST_BOT.md`.
- Unit tests of the bytes of every wrapper, and `tests/packet_coverage.py` (with its test), which fails when a wrapped packet has no example bot or the docs table is out of date.
- The example bot joins and leaves with `bot_game_logon`, `bot_enter_game` and `bot_leave_game` instead of raw packets.
- README: list of actions by theme, the example bots, troubleshooting.
- Fixed: `scripts/build.sh` did not compile `src/bot_ext.cpp`, so the examples failed to link.
- `bot_item_skill_fit`: whether a held item, put in the weapon hand, passes the engine's Skills.txt item type test for a skill.
- `BotSkill.weaponBlocked`: 1 when the equipped weapons do not allow the skill now (engine `CanUseSkill` code 2).
- `bot_string`: any locale string by id, for the mercenary's name (MonStats names every hireling "an evil force").
- Redivivus pin moved to `d645118fd1ad` (100% byte match); engine calls use the new unprefixed names.
- `bot_skill_desc`: skill tree tab, row, column and name of a skill (SkillDesc.txt).
- `bot_self_stats`: player stat totals (GetUnitStat layer 0, items included) for a list of stat ids.
- `bot_self_resists`: raw fire, cold, lightning and poison resists of the player (stats 39, 43, 41, 45).
- `Replay::resetTimeline` and `Replay::clear`, for recorders that write a replay as a stream of self-contained segments.

- Bot API as a C header usable from C and C++, with one return-value convention for every function.
- State reads: self, stats, animation mode, monsters and monster details, items, skills, level id, level points and warps, collision, objects, map seed, monster and level names from the game's own string tables.
- Actions: move (`0x03`), attack (`0x06`), drink a potion (`0x26`).
- World changes for mods, scenarios and tests (engine calls, not packets): `bot_teleport`, `bot_warp_to_level`, `bot_spawn_object` (chests), `bot_remove_object`, `bot_remove_monster`, `bot_set_vitals`, `bot_set_gold`, and the pure helpers `bot_level_act` and `bot_level_is_town`. Each is exercised by the new `BOT_STAGE=M` task of the example bot and the smoke test.
- Faster than real time: `bot_set_frame_rate`, `bot_game_frame`, `bot_pump_pass`, and the `SPEED` presets of the example bot.
- Example bot with four tasks: kill a spawned monster, explore and kill, drink a belt potion, and exercise the world-changing calls. It gives up on a target it cannot reach and picks another one.
- Replay recorder and offline viewer (replay format v2), with Pause, Restart (also the `R` key) and a Bank menu.
- Replay events: `leave` before each `area` (level changes take no loading time in the headless server), and `loot` events (item quality in `q`) from new items in the bags; the viewer logs "Left"/"Entered" and has an Items menu (all, set/rare/unique, none). `BotItem` gets a `quality` field.
- Item names: `BotItem.name` and `BotGroundItem.name` (and `BotGroundItem.qty`, the gold of a pile), read from the game's tables: base name, magic prefix and suffix, rare name, unique and set name. The recorder stores them in `loot` events, and writes `gold` events when the gold of the character rises; the viewer shows `Picked up Boots`, `Picked up 12 gold` and a gold counter.
- Real loot run: `BOT_STAGE=K` kills monsters in Blood Moor and picks up their drops (gold and items) until `BOT_ITEMS` items (default 2) and `BOT_GOLD` gold piles (default 1) are picked up, joining a new game when a map has no monster left. `replays/LootRun.json` is such a run.
- Runs use one map seed per game (`BOT_SEEDS`, default: base seed plus 1000 per game), and the viewer clears the map when the game changes (area field `g`).
- Runs: `BOT_STAGE=R` of the example bot kills `BOT_KILLS` monsters (default 10), leaves the game, joins a new game with the same character and repeats, `BOT_RUNS` times (default 2). The engine's character save on leave is kept and loaded on the next join; the bot checks that experience carries over and that each game starts in town. The recorder writes `exit` and `join` events, and `replays/RunsDemo.json` is such a recording.
- Item pickup, tested for real: `bot_ground_items`, `bot_pickup_item` (packet `0x16`) and the test helper `bot_drop_item`; `BOT_STAGE=L` of the example bot drops items, picks them up and checks their quality in the bags; `replays/LootDemo.json` is that run recorded, with the loot events the viewer's Items menu filters.
- Replay bank: `replays/` holds one replay per class (Barbarian, Necromancer, Sorceress) and three demos (`RunsDemo`, `LootDemo`, `LootRun`), recorded by `scripts/record_bank.sh` with the real area, monster and item names and the map of the areas visited, read from the game at run time. `scripts/record_bank.sh --schematic` records replays without any game name or map into `replays/schematic/` (not committed). The README and NOTICE explain that these replays contain game content, and that the project is unofficial. `scripts/run_recorder.sh` takes a class as its third argument.
- Level 1 saves for all seven classes; the Sorceress and the Necromancer carry their start skill (Fire Bolt, Raise Skeleton) as the engine gives it.
- Why a read returned nothing: `bot_last_error()` returns a `BotStatus` (`BOT_NO_GAME`, `BOT_GAME_BUSY`, `BOT_NO_PLAYER`, `BOT_NO_DATA`) set by every read that looks up the game and the player, and `bot_status_name()` gives its name.
- Unit tests, an end-to-end smoke test, and CI for everything that needs no game files (including ShellCheck).
