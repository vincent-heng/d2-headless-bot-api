# The campaign bots

Seven bots, one per class, that are written to play the whole of Normal difficulty: from the level 1 save of `saves/` through the five acts to Baal. They are the long example of this repository: read [`FIRST_BOT.md`](FIRST_BOT.md) and `examples/scenarios/` first.

> **Status (2026-12-22): all seven classes went from level 1 to Baal on the same, unchanged code, commit `b353ddb`.** Five did it in one go. The Druid and the Necromancer needed one restart each: the engine crashed in act 5 and the bot went on from its last save. A second series on `42c2d65`, the last commit that changed the bots, took six of the seven classes to Baal without an engine crash.

Series of 2026-12-22, commit `b353ddb`, one run per class from the saves in `saves/`, seven bots side by side with the settings of `SPEED=max`:

| Class | Level at the end | Quests done | Games | Deaths | Game time | Engine crashes |
| :-- | --: | :-- | --: | --: | --: | --: |
| Paladin | 36 | 23 of 23 | 94 | 3 | 26 h | 0 |
| Barbarian | 36 | 23 of 23 | 95 | 10 | 32 h | 0 |
| Amazon | 37 | 22 of 23 | 100 | 7 | 38 h | 0 |
| Sorceress | 37 | 22 of 23 | 107 | 10 | 38 h | 0 |
| Assassin | 37 | 23 of 23 | 104 | 0 | 55 h | 0 |
| Necromancer | 42 | 22 of 23 | 172 | 18 | 106 h | 1 |
| Druid | 41 | 22 of 23 | 188 | 4 | 113 h | 1 |

The quest that is missing in four rows is `barbarians`, the rescue of the prisoners in act 5. The game does not need it, and an engine bug makes it fragile (see [Known limits](#known-limits)). One run per class says little about luck: another run of the same class can take twice as long.

Second series, same day and settings, commit `42c2d65`:

| Class | Level at the end | Quests done | Games | Deaths | Game time | Engine crashes |
| :-- | --: | :-- | --: | --: | --: | --: |
| Paladin | 37 | 22 of 23 | 98 | 6 | 30 h | 0 |
| Amazon | 38 | 23 of 23 | 143 | 7 | 50 h | 0 |
| Assassin | 37 | 22 of 23 | 114 | 3 | 63 h | 0 |
| Sorceress | 39 | 23 of 23 | 165 | 20 | 69 h | 0 |
| Barbarian | 40 | 23 of 23 | 318 | 15 | 83 h | 0 |
| Druid | 40 | 23 of 23 | 194 | 6 | 92 h | 0 |
| Necromancer | 37 | 16 of 23 | 231 | 13 | 124 h | 0 |

The Necromancer was stopped by hand: after 14 failed attempts at Diablo it had not tried him again for 37 hours of game time. Every second failure raises the level the bot asks for by one, and the hunting grounds of act 4 give little experience at that level. One class can differ a lot between two runs: the Barbarian needed 32 hours in the first series and 83 in the second, where the Ancients beat it 13 times. How much of that is luck and how much the code is not known.

The open problems are in the issues of the repository.

## Known limits

- **Time.** In the first series 46 to 71 % of the game time went into hunting for gold and levels, 13 to 29 % into town. The quests themselves took 5 to 21 %.
- **Diablo is the wall.** In the first series he took the Druid 80 hours and 12 failed attempts, and the Necromancer 13 failed attempts, eight of them deaths; in the second the Druid failed 10 times. The Necromancer can also be slow at Mephisto (31 hours and 6 deaths in the first series).
- **The Ancients** killed five of the seven classes at least once in the first series, and the Barbarian 13 times and the Sorceress 12 times in the second: leaving the summit starts the fight over, so the bot cannot go to town to heal.
- **The prisoners of act 5.** Each cage has two doors on the same spot. When both fall, the engine counts the prisoners twice: the quest can no longer be finished in that game, and the server can crash ([`API_NOTES.md`](API_NOTES.md#campaign-bots)). The bot breaks one door per cage, but a minion or an area skill can still break the other. The Necromancer leaves this quest out, because its skeletons break both.
- **After a crash of the engine**, start the same command again: the bot goes on from the save of its last finished game.

## Running one

```sh
scripts/build_redivivus.sh && scripts/build.sh
export D2_MPQ_DIR=/path/to/your/diablo2-1.14d
SPEED=max scripts/run_campaign.sh Sorceress         # Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin
SPEED=10 BOT_UNTIL=den scripts/run_campaign.sh Druid # a first try: stop after the Den of Evil
```

The character is saved to `build/progress/<class>.d2s` after every game. Run the same command again to go on from there, or with `RESTART=1` to start over. Several bots can run side by side, each with its own `BOT_PORT`.

| Variable | Meaning | Default |
| :-- | :-- | :-- |
| `SPEED` | 4, 7 or 10 times real time, or `max`: no frame limit, one processor core per bot, 120 to 195 times real time with seven bots side by side ([`SPEED.md`](SPEED.md#the-campaign-bots-at-full-speed)) | real time |
| `BOT_UNTIL` | stop (exit 0) once this quest is done; a wrong name prints the list | the whole campaign |
| `BOT_HOURS` | stop (exit 3) after the first game that ends past this many hours | no limit |
| `BOT_PORT` | port of the in-process server | 4123 |
| `BOT_MAP` | 0: do without `bot_level_map` and discover the levels on foot | 1 |
| `BOT_D2S`, `BOT_PROGRESS`, `BOT_FPS`, `BOT_PUMP_MS` | read by the programs in `build/campaign/`; the script sets them | |

Exit codes: 0 finished, 1 gave up (40 failures of one quest, or no game could be joined), 2 configuration error, 3 `BOT_HOURS` is over. The engine itself ends the process with 1 when it cannot open the game files.

## How it plays

One game per quest. A game starts in town: gear back from the corpse, identify, wear, sell, repair, potions, mercenary. Then the bot takes the first quest of the plan that is not done, hunts first if the character's level is too low for it, plays its steps and leaves the game. The save holds the quest record, the items and the waypoints, so a death or a crash costs one attempt. A failed quest is tried again in a new game with another map: a quest the next act does not need is skipped after three failures, and for the others the bot comes back one level stronger every second failure.

What keeps a character alive, learned from the runs:

- **Retreat, do not die.** A death costs gold and leaves the gear on a corpse; the healer in town is free. The bot opens a town portal when its life is low, or falls fast, and goes back in healed. The big bosses fall over many such trips, so they start with enough scrolls, potions and gold, and an attempt that runs out of scrolls is broken off alive.
- **Gold goes in the stash**, with only pocket money and the price of a repair kept in the purse.
- **Broken gear is worse than none**: a weapon at 0 durability blocks the skills that need it. The weapon is repaired first when the gold does not cover everything.
- **Step back when beaten.** Several deaths in a row send the bot to easier grounds, then to the act before (by waypoint) until it has a level and some gold more. Without any gold it fights next to a town and walks home to heal.
- **Do not leave a half-won fight.** A boss keeps its wounds, and seals and waves stay done, as long as the game lasts: out of scrolls or potions, the bot earns the next ones near town in the same game.
- **Do not pour gold into the mercenary.** Reviving one costs 6000 to 10000 gold at these levels, and one that dies again at once ate the money of repairs and potions (84,000 gold for one Amazon). The bot revives it at most once in 20 minutes of game time, unless it has eight times the price.
- **No ethereal gear.** It cannot be repaired, so it ends up broken in the middle of a fight.
- **Object ids change.** A level left and entered again can give its objects new ids: read the id of a seal again after every trip to town.
- **Forget what failed, at the next game.** A kind of monster that could not be hurt once is tried again in the next game; ignoring it for good left bots walking past everything they could have fought.

| File in `examples/campaign/` | Contents |
| :-- | :-- |
| `amazon.cpp` ... `assassin.cpp` | The class: stats, skills, attacks, buffs, weapons. **Start here to change how a bot plays** |
| `build.h`, `build.cpp` | What a class is made of, and the choices made from it: next point, attack, gear score |
| `plan.h`, `plan.cpp` | How the levels connect, the quests in order with their levels, where to hunt |
| `grid.h`, `grid.cpp` | Path search on the map of a level |
| `bot.h` | The verbs: `goTo`, `kill`, `talk`, `pickUp`, `transmute`, `townTrip`, ... |
| `campaign.cpp` | The loop above, time, potions, spending points |
| `navigate.cpp`, `fight.cpp`, `town.cpp` | Walking and travelling; fighting; vendors and gear |
| `quests.cpp` | The steps of the 23 quests, in the order they are played |
| `host.cpp`, `main.cpp` | The in-process server and the connection; `main` |

The verbs block, so a quest reads like a walkthrough. That works because the bot runs on its own stack: `tick()` hands control back to the server until its next frame. A verb that cannot do its job throws `Failed`, a death throws `Died`, and only the loop catches them. Never wait inside a `catch` block: the server runs on the same thread and its exceptions would mix with the bot's.

## Reading the log

`build/progress/<class>.log` holds the whole log of the last run, engine lines included. Every line of the bot starts with the game time, the game number, the act, the level id, the character level and the life:

```
[01:12:40 game 9 act 1 level 25 clvl 12 life 87/140] FAILED: countess: monster class 45 not found in level 25 (failure 1)
```

- `grep FAILED` gives every attempt that did not work, with the reason. The same reason several times in a row is a step to correct in `quests.cpp`.
- `grep plan:` gives one line per game with the state of every quest: `+` done, `-` to do, `x` skipped.
- `grep -B 20 FAILED` shows what led to it: `travel` (hops between levels), `walk` (doors, being stuck), `fight`, `town`, `quest`.

| Message | Likely cause |
| :-- | :-- |
| `no rectangle for level N`, `whole layout read` missing from the `map` lines | the whole-level reads (`src/bot_map.cpp`) failed; `BOT_MAP=0` does without them |
| `level N cannot be reached from level M`, `no route` | an exit was not found: compare with the `map` and `stairs` lines before it |
| `object class N not found`, `does not react` | a wrong class id, or an object that needs an earlier step |
| `line N of NPC M had no effect` | a wrong dialogue line, or a quest state that is not what the step expects |
| `quest item xyz did not drop` | the step before it did not count |
| `died in level N`, many times | too weak: raise the quest's level in `plan.cpp`, or change the class file |
| `out of time for this attempt` | 120 minutes of game time went by (more at the throne of Baal, with seals open and while a boss waits): usually walking back and forth, see the `walk` lines |
| `the way from A through B is blocked, near o419 m435` | something the map does not show stands there: object (`o`) and monster (`m`) classes within 7 cells |
| `out of town portals` | the fight took more trips to town than there were scrolls: more gold, or a higher level, before that quest |
| `both doors of a cage fell` | the engine bug of the prisoners' quest, see [Known limits](#known-limits); the next game starts it afresh |
| `no save from the engine` | the character did not change in this game, so the engine sent no save; nothing is lost |
| `the server refuses a point in skill N` | a prerequisite is missing before it in the class file |

## Tests

`scripts/test.sh` runs both, without game files. `tests/campaign_tests.cpp` checks the path search, the choices made from a build, that every quest level has a route from its town, and that each class only fights with skills it learns. `tests/campaign_sim.cpp` replaces the engine with a toy world of four levels and plays the bots to the end of the Den of Evil: hunting, stairs, fights, a death, trips to the vendor and back. It covers neither `host.cpp` nor any quest after the first.
