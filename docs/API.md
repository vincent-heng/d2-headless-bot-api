# API reference

Every function of [`src/bot_api.h`](../src/bot_api.h) that is not a client packet. The packets (`bot_move_to`, `bot_buy_item`...) are in [`PACKETS.md`](PACKETS.md). The header holds the signatures, the structs and the details of each field. [`API_NOTES.md`](API_NOTES.md) cites the engine source of each read and says what was checked in a run.

Rules that hold everywhere:

- A function that takes a game name reads or changes engine structs: call it on the server thread, from `on_tick`.
- A function that fills one struct returns 1, or 0 when the thing is not found. A function that fills an array returns the number of entries (0..cap), or -1. A function that returns one value returns it, or -1.
- After a read returned 0, -1 or nothing, `bot_last_error` says why.

The "Example" column names a bot of [`examples/`](../examples) that calls the function (`sc.` stands for `examples/scenarios/`).

## Why a read returned nothing

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_last_error` | `BotStatus` of the last read: ok, no game, game busy, no player, no data | sc. `world` |
| `bot_status_name` | the same as a string | sc. `world` |

## The character

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_self` | GUID, position, life, level, experience | every bot |
| `bot_stats` | mana, gold in the bags and the stash, unspent points, attributes (base and with bonuses), durability, repair cost | sc. `cube_stash`, `trade` |
| `bot_self_stats` | any stat by id, items included (ItemStatCost.txt) | sc. `world` |
| `bot_self_resists` | fire, cold, lightning and poison resist, without the difficulty penalty | sc. `world` |
| `bot_self_mode` | animation mode: 0 death, 1 neutral, 2 walk, 3 run, 6 town walk, 7 and 8 attack, 17 dead | sc. `movement` |
| `bot_skill_delayed` | whether the delay of the last spell still runs | sc. `world` |
| `bot_difficulty` | 0 Normal, 1 Nightmare, 2 Hell | sc. `world` |

## States, skills in hand, players and pets

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_unit_states` | the states (States.txt) of a player, monster or missile, with the time left | sc. `senses` |
| `bot_has_state` | whether a unit is in one state: a shout, a curse, freezing, a shrine boost (`BOT_STATE_*`) | sc. `senses` |
| `bot_selected_skills` | the skills on the left and right buttons, and the item whose charges they use | sc. `senses`, `skills` |
| `bot_hotkeys` | the skill hotkeys that are set | sc. `senses`, `skills` |
| `bot_weapon_set` | the weapon set in hand, 0 or 1 | sc. `senses` |
| `bot_players` | every player of the game: name, class, level, position, life, level area, party | sc. `senses` |
| `bot_pets` | the mercenaries and summons of every player, with their owner | sc. `senses`, `merc` |
| `bot_interacted_npc` | the NPC the server holds the character to be talking to | sc. `world` |

## Monsters, missiles and corpses

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_monsters` | the monsters around: class, position, life, mode, champion or unique, enchants, resists, and `corpse` (what skills can still use the body) | sc. `senses`, `skills` |
| `bot_monster_info` | alignment, level, town NPC, shaman, immunity of one monster | sc. `world` |
| `bot_monster_hp_range` | MonStats.txt hit points of a class (table values, not the real life) | sc. `world` |
| `bot_missiles` | the missiles in flight: class, position, target, owner, skill | sc. `senses` |
| `bot_player_corpse` | the character's own body after a death | sc. `world` |

## Items

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_items` | every held item with its place, name, quality, equipment figures and magic properties | sc. `inventory`, `belt` |
| `bot_item_extras` | crafting facts of the held items: item level, sockets and what is in them, runeword | sc. `cube_stash` |
| `bot_item_charges` | every charged skill of an item | sc. `senses` |
| `bot_item_skill_fit` | whether a weapon passes the type test of a skill | sc. `world` |
| `bot_item_kind` | kind and tier of an item code (no game needed) | sc. `world` |
| `bot_ground_items` | the items on the ground around | sc. harness, `simple_bot` |
| `bot_skills` | the skills the character has, with hard points and bonus | sc. `senses`, `skills` |
| `bot_skill_desc` | tree tab, row, column and name of a skill | campaign bots |
| `bot_skill_town` | whether a skill can be used in town | sc. `world` |

## Levels, maps and objects

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_level_id` | the level the character is in | every bot |
| `bot_level_act`, `bot_level_is_town` | the act of a level, whether it is a town (no game needed) | sc. `world` |
| `bot_level_info` | monster level and waypoint number of a level | sc. `world` |
| `bot_level_rect` | the rectangle of a level | sc. `world` |
| `bot_level_point` | the centre, a corner or the first warp of a level | sc. `world`, `simple_bot` |
| `bot_level_warps` | the warp points of a level | sc. `world`, `simple_bot` |
| `bot_level_exits` | where a level leads, and where each exit is | sc. `world` |
| `bot_level_waypoint` | where the waypoint of a level is | sc. `world` |
| `bot_level_presets` | the units the map places at fixed spots | sc. `world` |
| `bot_level_map` | the walkable cells of a whole level, visited or not | sc. `world` |
| `bot_collision` | the walkable cells of the loaded rooms | sc. harness, `simple_bot` |
| `bot_shot_clear` | whether a missile flies between two points | sc. `world` |
| `bot_objects` | the objects around: chests, doors, shrines, portals, stash | sc. `cube_stash`, `waypoint_respawn` |
| `bot_object_info` | which shrine an object is (`BotShrine`), where a portal leads | sc. `senses` |
| `bot_object_is_waypoint`, `bot_object_is_door` | what an object class is (Objects.txt) | sc. `world` |
| `bot_warp_units` | the stairs and tiles around, targets of `bot_interact` | sc. `world` |
| `bot_warp_dest` | the level a staircase leads to | sc. `world` |

## Quests

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_quest_state` | one bit of the character's quest record | sc. `world` |
| `bot_waypoint_active` | whether a waypoint is activated | sc. `world` |
| `bot_true_tomb` | Tal Rasha's true tomb, once the quest log shows it | sc. `world` |
| `bot_staff_tomb` | the tomb of this game that takes the Horadric Staff | sc. `world` |

## Town

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_store_items` | what the open store sells, with prices | sc. `trade` |
| `bot_gamble_items` | what the gamble window offers | sc. `trade` |
| `bot_merc` | the hired mercenary, alive or dead | sc. `merc` |
| `bot_merc_items` | what the mercenary wears | sc. `merc` |
| `bot_merc_extras` | crafting facts of what the mercenary wears, among them the runeword each forms | sc. `merc` |
| `bot_merc_offers` | the mercenaries an NPC offers, with their price | sc. `merc` |

## Names and recipes

| Function | Gives | Example |
| :-- | :-- | :-- |
| `bot_monster_name`, `bot_level_name`, `bot_super_unique_name` | names from the game's string tables, UTF-8 | sc. `world` |
| `bot_string` | any string by id (a mercenary's name) | sc. `world` |
| `bot_cube_recipes` | the cube recipes with named inputs | sc. `world` |
| `bot_runeword_defs` | the runewords | sc. `world` |
| `bot_unlock_server_runewords`, `bot_unlock_ladder_recipes` | make the online-only runewords and ladder recipes work | sc. `world` |

## Connection, seed and speed

| Function | Does | Example |
| :-- | :-- | :-- |
| `bot_set_sender` | installs the function that sends the packets | every bot |
| `bot_set_seed` | forces the map seed of the next games | `simple_bot` |
| `bot_game_seed` | reads the seed of a game | sc. `world` |
| `bot_set_frame_rate`, `bot_pump_pass`, `bot_game_frame` | run a game faster than real time ([`SPEED.md`](SPEED.md)) | sc. harness |

## Changing the world (scenarios, mods, tests)

A real player cannot do any of these: they call the engine directly.

| Function | Does | Example |
| :-- | :-- | :-- |
| `bot_teleport`, `bot_warp_to_level` | move the character | sc. harness |
| `bot_spawn_monster`, `bot_remove_monster` | add or remove a monster | sc. `skills`, `simple_bot` |
| `bot_spawn_object`, `bot_remove_object` | add or remove an object | sc. `npc_dialog`, `world` |
| `bot_drop_item`, `bot_drop_item_code` | drop an item at the character's feet | `simple_bot`, sc. harness |
| `bot_remove_ground_item` | remove an item lying on the ground | sc. `senses` |
| `bot_identify_item` | mark an item identified | sc. `merc`, `senses` |
| `bot_set_vitals`, `bot_set_gold` | set life, mana, gold | sc. `skills`, `trade` |
| `bot_set_stat` | write one stat, for example the level or the unspent points | sc. `senses`, `merc` |

`bot_set_stat` writes the value and nothing else. The next experience gain recomputes the level from the experience, so set the level again when a scenario depends on it.

## Debugging

| Function | Does | Example |
| :-- | :-- | :-- |
| `bot_dump_state` | prints every read to stderr | sc. `world` |
| `bot_dump_levels` | prints the levels around to stderr | sc. `world` |
