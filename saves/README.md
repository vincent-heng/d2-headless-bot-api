# Level 1 characters

Five fresh level 1 characters, one per class, named after their class: Amazon, Paladin, Barbarian, Druid and Assassin. The example bot loads one of them (`BOT_D2S`).

They were generated with [@dschu012/d2s](https://github.com/dschu012/d2s) 2.0.36 from the game's own rules, not edited by hand and not copied from a game install: starting stats from CharStats.txt, the starting items of each class, and the item placement rule of the engine (`D2Game/Player/Player.cpp:290-345` in Redivivus). Each file holds only those generated values (stats, item codes and positions); no game asset or extracted data.

Sorceress and Necromancer are not included yet: their starting staff or wand carries a skill bonus that the generator did not implement.
