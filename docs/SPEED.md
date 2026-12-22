# Running faster than real time

A game can run several times faster than the game clock: about x4, x7, and x11 to x23 with the presets below. The bot's own logic stays in game time, so a bot does not need to know how fast it runs.

## Why `bot_set_frame_rate` alone does nothing

The Redivivus server loop runs at most one game frame per pass and sleeps about 30 ms between passes. Raising the frame rate shortens the frame period, but nothing changes until the passes are repeated. So the host, inside its `on_tick` callback, runs `bot_pump_pass()` (network in, one frame if one is due, network out) in a loop for a few milliseconds, and runs its bot step once per new game frame.

## Recipe (see `onTick` in `examples/simple_bot.cpp`)

1. Call `bot_set_frame_rate(fps)` once. The period is 1000 / fps whole milliseconds: 1000 fps is one frame per millisecond, and anything above it is a period of 0, no frame limit at all.
2. Start pumping only once the character is in the game (the example bot waits until it walks). With 2 ms frames, the join sometimes never completes.
3. In `on_tick`, loop for `pumpMs` of wall time: `bot_pump_pass()`, read the frame counter with `bot_game_frame`, and run the bot step when it advanced. Real time runs about two server passes per 25 fps frame, so step twice per game frame to keep the same rhythm.
4. Count bot timers in bot steps or game frames, never in wall time or server passes. If one bot step spans many frames, swing resends and potion timing come too late.

## Presets and measurements

`SPEED=4|7|10 scripts/run_example.sh` sets `BOT_FPS` and `BOT_PUMP_MS` as in the table; you can also set them yourself.

Measured on 2026-12-09 with the example bot's explore task (`BOT_STAGE=B`: walk from the Rogue Encampment to Blood Moor, explore, kill the first monster; Barbarian; seeds 12345, 777, 4242, 99 and 2026), run through the recorder, which prints game time and wall time. Machine: AMD Ryzen 7 5800H (8 cores, 16 threads), Ubuntu 26.04 under WSL 2, clang 21.1.8, one process at a time. Speed = game seconds / wall seconds, from the bot's first step to its last; add about 1.5 s of server start and join to each run.

| Preset | `BOT_FPS` | `BOT_PUMP_MS` | Runs OK | Speed | Game time of a run |
| :-- | --: | --: | :-- | :-- | :-- |
| real time | unset | unset | 5 of 5 | x1.0 | 9 to 42 s |
| `SPEED=4` | 100 | 25 | 5 of 5 | x3.4 to x3.8 | 10 to 42 s |
| `SPEED=7` | 250 | 12 | 5 of 5 | x6.4 to x8.8 | 10 to 41 s |
| `SPEED=10` | 1000 | 25 | 160 of 160 (see below) | x11.2 to x23.0 | 10 to 34 s |

At `SPEED=10`, the first sweep had 2 timeouts in 19 runs. They came from the example bot, not from the speed-up: the character sometimes stops short of a far target (the engine's walk to attack stalls), and the bot kept resending the attack until its time budget ran out. The bot now gives up on a target when it is out of melee range and neither moves nor swings for about 4 seconds, and picks another one. After that change, 160 runs at `SPEED=10` (seeds 12345, 2026, 99 and 777, with and without the recorder, from a fresh clone) all passed; 26 of them gave up on one target on the way. Above x10 the gain is bounded by the 1 ms minimum frame period and by the time the engine needs per frame.

Runs are not deterministic: the same seed gives the same map, but monster movement and fights can differ from one run to the next, even at real time.

## The campaign bots at full speed

`SPEED=max scripts/run_campaign.sh` sets `BOT_FPS=2500` and `BOT_PUMP_MS=250`: no frame limit, and 250 ms of computing for each sleep of the server loop. Each bot then keeps one processor core busy. Measured on 2026-12-22 on the same machine, seven campaign bots side by side:

| `BOT_FPS` | `BOT_PUMP_MS` | Speed of each bot |
| --: | --: | :-- |
| 1000 | 25 | about x35 |
| 2500 | 250 | x120 to x195 |

What held the first setting back was the sleep between two passes, not the processor. The example bot and the scenarios have no such preset: they were not tried with it.

## The recorder at speed

The recorder samples per engine frame, not per server pass, and its times are engine frames / 25. A replay recorded at x10 therefore has the same time base as one recorded in real time (see [`REPLAY_FORMAT.md`](REPLAY_FORMAT.md)).
