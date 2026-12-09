# Running faster than real time

A run can go about 4x to 14x faster than the game clock. Measured with a kill-10 run of a separate bot (10 Blood Moor kills, 5 seeds per setting, one process, `Barbarian` save); the example bot uses the same mechanism.

## Why `bot_set_frame_rate` alone does nothing
The server loop runs at most one game frame per pass and sleeps about 30 ms per pass. Lowering the frame period changes nothing until the passes are repeated. So the host does this inside `on_tick`: `bot_pump_pass()` (network in, one frame if due, network out) in a loop for a few ms, and runs its bot step per game frame.

## Recipe (see `examples/simple_bot.cpp`, `onTick`)
1. `bot_set_frame_rate(fps)` once. The period is 1000/fps whole ms, so 1000 fps (1 ms) is the useful maximum.
2. Start pumping only after the character is set up (here: once the bot is walking). With 2 ms frames the join sometimes never completes (1 run in 5 failed).
3. Loop for `pumpMs` of wall time: `bot_pump_pass()`, read the frame counter with `bot_game_frame`, and when it advanced run the bot step. Real time runs two passes per 25 fps frame, so step twice per game frame.
4. Count bot timers in game frames (bot steps), not in server passes. If one bot step spans about 10 frames, potions, swing resends and portal waits come too late (x10 passed 7 of 10 runs before this change, x20 and above failed).

## Settings and results
| RD_FPS | RD_PUMP_MS | Speed | Runs OK | Wall per run |
|---|---|---|---|---|
| unset | unset | x0.9 of the game clock | 5/5 | 40 to 60 s |
| 100 | 25 | x4.0 | 5/5 | 12 to 18 s |
| 250 | 12 | x6.6 to 7.7 | 5/5 | 5 to 8 s |
| 1000 | 25 or 60 | x8.7 to 13.8 | 5/5 each | 3 to 6 s |

The gain flattens near x10 to x14: a fixed real-time join of about 3 s and the engine's frame speed (one frame per 1 to 2 ms) bound the wall time. CPU stays low (2 to 10% of a core).

## Use
`SPEED=4|7|10 scripts/run_example.sh Barbarian 12345` sets these presets (x4 = 100/25, x7 = 250/12, x10 = 1000/25), or set `RD_FPS` and `RD_PUMP_MS` yourself.

## Recorder caveat
The recorder samples once per server pass, so at x10 replay frames are up to about 1.4 s apart (0.5 s in real time), and replay times (passes / 25) are about twice the real game time. Runs are not deterministic: the same seed can give different fights even at real time.
