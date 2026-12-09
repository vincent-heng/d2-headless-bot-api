# Level 1 characters

Seven fresh level 1 characters, one per class, named after their class: Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid and Assassin. The example bot loads one of them (`BOT_D2S`).

They were generated with [@dschu012/d2s](https://github.com/dschu012/d2s) 2.0.36 from the game's own rules, not edited by hand and not copied from a game install: starting stats from CharStats.txt, the starting items of each class, and the item placement rule of the engine (`D2Game/Player/Player.cpp:290-345` in Redivivus). Each file holds only those generated values (stats, item codes and positions); no game asset or extracted data.

The Sorceress and the Necromancer also get their class's start skill as the engine gives it to a new character (`D2Game/Player/Player.cpp:272-291`): one level of Fire Bolt on the Sorceress's staff and one level of Raise Skeleton on the Necromancer's wand, as an item skill bonus (`item_singleskill`), and that skill as the right-hand skill. `bot_skills` reports it as `bonus=1` with no hard points; the example bot prints it at start.

The generator reads the starting values from tables extracted from the user's own game files, so it is not part of this repository. The `last_played` header field is fixed, so the same generator gives the same bytes.
