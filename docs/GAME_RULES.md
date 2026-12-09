# Game rules learned (read before every task)

- No attacks in town. Skills.txt `town` flag of Attack (skill 0) is 0 (`D2SkillsTxt::InTown`, `D2Common/D2Common.h:7389`; refusal in `D2Game/Skills/SkillsServer.cpp:3800-3806`). Towns: Rogue Encampment (level 1) and the other act towns (`Drlg.cpp:692`).
- Life, mana and stamina are stored in 1/256 units (value << 8). The d2s library does the shift itself (`d2s/lib/d2/attributes.js`, ids 6-11), so tools pass plain values. Attribute keys must be the library's names (`current_hp`, `max_hp`, ...), otherwise nothing is written.
- Levels are generated from the map seed. Exit direction, warp positions and walkable paths can differ per game. Never hardcode geometry or directions; read level data and collision at runtime.
- Town NPCs are monsters of unit type 1: never treat unit type 1 in level 1 as a target.
- The server does not echo a player's own movement. Read position in-process.
- WSL: use `wsl -d Ubuntu`; on Git Bash set `MSYS_NO_PATHCONV=1`.
- Characters are generated from game data, never hand-written: the level 1 saves in `saves/` use the starting values of CharStats.txt and the item tables, with the placement rule of `Player.cpp:290-345` of the engine. Sorceress and Necromancer are not included (their start skill is an item stat the generator did not implement).
