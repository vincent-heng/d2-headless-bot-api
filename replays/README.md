# Replay bank

One replay per class (plus the LootDemo and RunsDemo), recorded by `scripts/record_bank.sh` from the example bot (`BOT_STAGE=B`: walk from town to Blood Moor, find a monster and kill it), at a fixed map seed per class: Barbarian 12345, Necromancer 2026, Sorceress 777.

They are schematic replays: no level names, no monster names and no collision map from the game's files, only the path of the character, its life, experience and kills, so the files contain no Blizzard data and stay around 12 kB. See [`docs/REPLAY_FORMAT.md`](../docs/REPLAY_FORMAT.md).

`RunsDemo.json` is a run of two games (`BOT_STAGE=R`, seed 12345, Barbarian): 10 kills, leave, join a new game with the same character, 10 more kills; the log shows `Left game 1 of 2` and `Joined game 2 of 2`.

`LootDemo.json` is another run (`BOT_STAGE=L`, seed 777, Sorceress): she drops items of every quality at her feet and picks them up, so the viewer's **Items** menu has loot events to filter.

Open them from the viewer's **Bank** menu (serve the repository with `python3 -m http.server` and open `/viewer/replay_viewer.html`), or with **Load replay**.
