# The campaign bots

Seven bots, one per class, that are written to play the whole of Normal difficulty: from the level 1 save of `saves/` through the five acts to Baal. They are the long example of this repository: read [`FIRST_BOT.md`](FIRST_BOT.md) and `examples/scenarios/` first.

> **Status: run against the real game on 2026-12-22, at about 25 times real time. Three of the seven classes finished Normal (Amazon, Paladin, Druid); the other four stopped in acts 4 and 5.** The runs were made while the bots were being corrected, so each character went through several versions of the code: no bot has played the campaign from level 1 to Baal with the final version in one go. What each fact rests on is in [`API_NOTES.md`](API_NOTES.md#campaign-bots).

| Class | Level | Quests of the plan done | Left |
| :-- | :-- | :-- | :-- |
| Amazon | 37 | 23 of 23 | nothing: Baal is dead |
| Paladin | 39 | 23 of 23 | nothing: Baal is dead |
| Druid | 39 | 23 of 23 | nothing: Baal is dead |
| Barbarian | 43 | 22 of 23 | Baal: reached him, best attempt known left him 21707 of 26484 life |
| Assassin | 38 | 22 of 23 | Baal |
| Sorceress | 39 | 21 of 23 | the Ancients, Baal |
| Necromancer | 36 | 16 of 23 | Diablo, then all of act 5 |

The four that are left fail with `out of town portals`: they earn less than their potions, repairs and mercenary cost, and go back and forth between hunting and the boss. Weak gear is a likely reason (the Barbarian still carries a 17-33 weapon at level 43), not a proven one. A better gear and gold policy (`town.cpp`) is the next thing to work on.

## Running one

```sh
scripts/build_redivivus.sh && scripts/build.sh
export D2_MPQ_DIR=/path/to/your/diablo2-1.14d
SPEED=10 scripts/run_campaign.sh Sorceress          # Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin
SPEED=10 BOT_UNTIL=den scripts/run_campaign.sh Druid # a first try: stop after the Den of Evil
```

The character is saved to `build/progress/<class>.d2s` after every game. Run the same command again to go on from there, or with `RESTART=1` to start over. Several bots can run side by side, each with its own `BOT_PORT`.

| Variable | Meaning | Default |
| :-- | :-- | :-- |
| `SPEED` | 4, 7 or 10 times real time ([`SPEED.md`](SPEED.md)) | real time |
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
- **Keep the mercenary alive.** Reviving one costs 6000 to 10000 gold at these levels, so the casters save for it.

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
| `out of time for this attempt` | 75 minutes of game time went by (more at the throne of Baal and while a boss waits): usually walking back and forth, see the `walk` lines |
| `the way from A through B is blocked, near o419 m435` | something the map does not show stands there: object (`o`) and monster (`m`) classes within 7 cells |
| `out of town portals` | the fight took more trips to town than there were scrolls: more gold, or a higher level, before that quest |
| `the server refuses a point in skill N` | a prerequisite is missing before it in the class file |

## Tests

`scripts/test.sh` runs both, without game files. `tests/campaign_tests.cpp` checks the path search, the choices made from a build, that every quest level has a route from its town, and that each class only fights with skills it learns. `tests/campaign_sim.cpp` replaces the engine with a toy world of four levels and plays the bots to the end of the Den of Evil: hunting, stairs, fights, a death, trips to the vendor and back. It covers neither `host.cpp` nor any quest after the first.
