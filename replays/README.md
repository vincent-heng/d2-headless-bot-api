# Replay bank

Replays recorded by `scripts/record_bank.sh` from the example bot. There are two kinds.

## Committed replays: schematic

`Barbarian`, `Necromancer` and `Sorceress` (`BOT_STAGE=B`: walk from town to Blood Moor, find a monster and kill it, map seeds 12345, 2026 and 777), plus three demos:

- `RunsDemo.json` (`BOT_STAGE=R`, Barbarian, seeds 12345 then 777): 10 kills, leave, join a new game with the same character, 10 more kills. The log shows `Left game 1 of 2` and `Joined game 2 of 2`; the second game has its own map.
- `LootDemo.json` (`BOT_STAGE=L`, Sorceress): she drops items of every quality at her feet and picks them up, so the viewer's **Items** menu has loot events to filter.
- `LootRun.json` (`BOT_STAGE=K`, Barbarian): she kills monsters in Blood Moor and picks up what they drop, gold and items, until she has 2 items and a pile of gold.

These contain no Blizzard data: that is why areas are called `Area 1` and `Area 2` instead of Rogue Encampment and Blood Moor, monsters `Monster 19`, items just `Item` with their quality, and the map is only a corridor around the path walked. Level and monster names, item names and the collision map are read from the game's own data files, so they are not committed. See [`docs/REPLAY_FORMAT.md`](../docs/REPLAY_FORMAT.md).

## Local replays: real names and maps

```
D2_MPQ_DIR=<your 1.14d folder> scripts/record_bank.sh --full
```

records the same six replays into `replays/local/` (ignored by git) with the real level names (Rogue Encampment, Blood Moor), monster names, item names ("Boots", "Glimmering Short Staff of Energy") and the real collision map of every level visited, read from your own game files through the engine. They are for your own use. The viewer's **Bank** menu lists them under "Local".

## Viewing

Serve the repository (any static file server, for example `python3 -m http.server`) and open `/viewer/replay_viewer.html`, then pick a replay in the **Bank** menu; or open the viewer file directly and use **Load replay**.
