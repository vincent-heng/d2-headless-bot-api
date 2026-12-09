# Replay bank

Replays recorded by `scripts/record_bank.sh` from the example bot. Each one is a JSON file ([`docs/REPLAY_FORMAT.md`](../docs/REPLAY_FORMAT.md)) with the real area, monster and item names and the map of the areas visited, read from the game at run time. The project is unofficial and not affiliated with Blizzard Entertainment; see the main README, "Replays and game content".

- `Barbarian`, `Necromancer`, `Sorceress` (`BOT_STAGE=B`): walk from the Rogue Encampment to Blood Moor, find a monster and kill it. Map seeds 12345, 2026 and 777.
- `RunsDemo.json` (`BOT_STAGE=R`, Barbarian, seeds 12345 then 777): 10 kills, leave the game, join a new game with the same character, 10 more kills. The log shows `Left game 1 of 2` and `Joined game 2 of 2`, and the second game has its own map.
- `LootDemo.json` (`BOT_STAGE=L`, Sorceress): she drops items of every quality at her feet and picks them up, so the viewer's **Items** menu has something to filter.
- `LootRun.json` (`BOT_STAGE=K`, Barbarian): she kills monsters in Blood Moor and picks up what they drop, gold and items, until she has 2 items and a pile of gold. The drops differ from one recording to the next.

The files stay under 400 kB. `scripts/record_bank.sh --schematic` records the same set into `replays/schematic/` (ignored by git) without any game name or map: areas are `Area 1`, items `Item`, and the map is a corridor along the path.

## Viewing

Serve the repository (any static file server, for example `python3 -m http.server`) and open `/viewer/replay_viewer.html`, then pick a replay in the **Bank** menu; or open the viewer file directly and use **Load replay**.
