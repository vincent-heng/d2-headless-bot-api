# Replay bank

One replay per class, recorded by `scripts/record_bank.sh` from the example bot (`BOT_STAGE=B`: walk from town to Blood Moor, find a monster and kill it), at a fixed map seed per class: Barbarian 12345, Necromancer 2026, Sorceress 777.

They are schematic replays: no level names, no monster names and no collision map from the game's files, only the path of the character, its life, experience and kills, so the files contain no Blizzard data and stay around 12 kB. See [`docs/REPLAY_FORMAT.md`](../docs/REPLAY_FORMAT.md).

Open them from the viewer's **Bank** menu (serve the repository with `python3 -m http.server` and open `/viewer/replay_viewer.html`), or with **Load replay**.
