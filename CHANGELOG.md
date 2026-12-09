# Changelog

## Unreleased

First public version.

- Bot API as a C header usable from C and C++, with one return-value convention for every function.
- State reads: self, stats, animation mode, monsters and monster details, items, skills, level id, level points and warps, collision, objects, map seed, monster and level names from the game's own string tables.
- Actions: move (`0x03`), attack (`0x06`), drink a potion (`0x26`).
- Faster than real time: `bot_set_frame_rate`, `bot_game_frame`, `bot_pump_pass`, and the `SPEED` presets of the example bot.
- Example bot with three tasks: kill a spawned monster, explore and kill, drink a belt potion. It gives up on a target it cannot reach and picks another one.
- Replay recorder and offline viewer (replay format v2).
- Level 1 saves for all seven classes; the Sorceress and the Necromancer carry their start skill (Fire Bolt, Raise Skeleton) as the engine gives it.
- Unit tests, an end-to-end smoke test, and CI for everything that needs no game files (including ShellCheck).
