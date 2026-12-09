# Engine facts a bot author needs

Rules of the 1.14d engine that shape how a bot must behave. Engine paths are relative to the Redivivus `Source` folder at the pinned commit.

- **No attacks in town.** Each skill has a Skills.txt `town` flag; Attack (skill 0) has 0, and the server refuses such skills in a town (`D2SkillsTxt::InTown`, `D2Common/D2Common.h:7389`; refusal in `D2Game/Skills/SkillsServer.cpp:3800-3806`). Read it with `bot_skill_town`. The Rogue Encampment is level 1; the other act towns are listed in `Drlg.cpp:692`.
- **Town NPCs are monsters.** They are units of type 1, like enemies, so `bot_monsters` returns them. Check `bot_monster_info`: town NPCs have `npc` set and alignment 1, hostile monsters alignment 0. Some NPCs walk around and can stand right at the town exit.
- **Life and mana are fixed point.** The engine stores them in 1/256 units (`value << 8`). The API returns whole points; `BotMonster.lifeRaw` keeps the raw value.
- **MonStats.txt hit points are not a monster's life.** The engine scales them by the monster level (MonLvl.txt) when the monster spawns. Read the real value from `BotMonster.maxlife`.
- **Maps come from the seed.** Exit direction, warp positions and walkable paths change from one seed to another. Never hard-code geometry or directions: read level points, warps and collision at run time (`bot_level_point`, `bot_level_warps`, `bot_collision`), as the example bot does. `bot_set_seed` makes a map reproducible.
- **Only nearby rooms are loaded.** Collision and units exist only for the rooms around the player. Cells outside them read 0 (unknown) in `bot_collision`.
- **The server does not echo your own movement.** A raw client does not receive its own position updates; read the position in-process with `bot_self`.
- **One attack at a time.** Sending a new attack while a swing is running restarts the swing, and the hit frame is never reached. Wait for the own animation mode to show a swing (7 or 8, `bot_self_mode`) and to leave it before the next attack.
- **Joining needs real time.** At very short frame periods (2 ms) the join sometimes never completes. Speed up only once the character is in the game ([`SPEED.md`](SPEED.md)).
- **Games are not deterministic.** The same seed gives the same map, but monster behaviour and fights can differ between runs, even at real time.
