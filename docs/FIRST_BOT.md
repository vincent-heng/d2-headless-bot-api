# Writing your first bot

This tutorial builds a bot that walks to Akara in the Rogue Encampment, buys her cheapest healing potion, checks that the gold went down and says so in the chat. The finished program is [`examples/scenarios/first_bot.cpp`](../examples/scenarios/first_bot.cpp); `scripts/build.sh` builds it and `scripts/run_scenario.sh first_bot` runs it.

You need a build (see the README: `scripts/build_redivivus.sh`, then `scripts/build.sh`) and your own Diablo II 1.14d files in `D2_MPQ_DIR`.

## 1. How a bot works

The bot and the game server run in one process. Every game frame the server calls your `on_tick` callback on its own thread; there the bot

- **reads** the game state straight from the engine (`bot_self`, `bot_monsters`, `bot_items`, `bot_store_items`, ...), and
- **acts** by sending ordinary client packets (`bot_move_to`, `bot_interact`, `bot_buy_item`, ...), exactly what a game client would send.

The server checks every packet like it checks a real client's, so a bot cannot do what a player could not. When the server refuses a packet nothing happens: the bot learns it by reading the state again.

Hosting the server, joining with a character and leaving take about two hundred lines ([`examples/simple_bot.cpp`](../examples/simple_bot.cpp) shows them in full). The example harness ([`examples/scenario.h`](../examples/scenario.h)) does that part for you: you write a list of **tasks**, and it runs them one after the other once the character is in the game, then leaves.

## 2. Tasks

A task is a name and a function called once per bot step (about 50 times per game second) with a context `Ctx& c`:

- `c.game`, `c.name`: the game and character names every read takes;
- `c.me`: the player (`BotSelf`: GUID, position, life), refreshed before each call;
- `c.t`: steps since the task started;
- `c.v["key"]`: values the tasks pass on to each other (GUIDs, prices).

It returns `TASK_RUN` (call me again), `TASK_NEXT` (done) or `TASK_FAIL` (stop, the bot failed). Three builders cover most needs:

```cpp
act("buy the potion", [](Ctx& c) { bot_buy_item(...); }, 12);      // run once, then wait 12 steps
until("the gold went down", [](Ctx& c) { return ...; }, 75);         // wait for a condition, fail after 75 steps
teleportNear("get near Akara", npcAt(kAkara, "akara"), 15, 10);      // test helper: jump 10 to 15 cells from her
```

`until` prints `[check] the gold went down: ok` or `FAILED`; with `false` as last argument a miss is only reported, not a failure.

## 3. The bot, step by step

**Give it some gold.** The harness joins with a new level 1 character, which has no gold. `setGold` calls `bot_set_gold`, a world change meant for tests (it is not a packet a client could send):

```cpp
s.push_back(setGold(1000));
```

**Find Akara and walk to her.** Town NPCs are monsters (unit type 1); Akara is class 148 (`kAkara` in [`examples/scenarios/common.h`](../examples/scenarios/common.h)). `npcAt` finds her with `bot_monsters` and stores her GUID in `c.v["akara"]`. `bot_walk_to_unit` (packet 0x02) makes the server walk the character to her:

```cpp
s.push_back(teleportNear("get within 15 cells of Akara", npcAt(kAkara, "akara"), 15, 10));
s.push_back(act("walk to Akara", [](Ctx& c) { bot_walk_to_unit(BOT_UNIT_MONSTER, c.v["akara"]); }, 1));
s.push_back(until("next to Akara", [](Ctx& c) {
    BotMonster m;
    return findMonster(c, kAkara, &m) && dist2(c.me.x, c.me.y, m.x, m.y) <= 25;
}, kTicksPerSecond * 10));
```

**Open her store.** A client opens a store in three packets: interact with the NPC (0x13), start the dialogue (0x2F), pick the menu entry (0x38, 1 = trade). `openNpc` sends them with a short wait in between:

```cpp
openNpc(s, "akara", kMenuTrade);
```

**Choose a potion.** Once the trade menu is open, `bot_store_items` lists what Akara sells, with the price the server will charge. `BIK_HEALTH` is the item kind of healing potions:

```cpp
BotStoreItem st[128];
const int n = bot_store_items(c.game, c.name, c.v["akara"], st, 128);
for (int i = 0; i < n; i++)
    if (st[i].kind == BIK_HEALTH && (best < 0 || st[i].price < st[best].price)) best = i;
```

**Buy it and check.** `bot_buy_item` sends packet 0x32 (tab 0 = store, no belt fill). The server prices the item itself and takes the gold; without enough gold it refuses and answers with packet 0x2A, code 0x0C. The bot checks with `bot_stats`:

```cpp
s.push_back(act("buy the potion", [](Ctx& c) {
    c.v["gold"] = (uint32_t)stats(c).gold;
    bot_buy_item(c.v["akara"], c.v["potion"], 0, 0, (int)c.v["price"]);
}, 1));
s.push_back(until("the gold went down", [](Ctx& c) { return stats(c).gold < (int)c.v["gold"]; }, kTicksPerSecond * 3));
```

**Close and talk.** `bot_npc_close` (0x30) ends the dialogue, `bot_chat` (0x15) says a line to everyone (pass a character name as second argument to whisper).

**Run it.** `main` hands the list to the harness, which hosts the server, joins with `bot_game_logon` and `bot_enter_game`, runs the tasks, leaves with `bot_leave_game` and returns 0 when every hard check passed:

```cpp
return scenario_main("first_bot: buy a healing potion from Akara", s);
```

```sh
scripts/build.sh
D2_MPQ_DIR=/path/to/your/diablo2-1.14d scripts/run_scenario.sh first_bot
```

## 4. Going further

- Add your file to `examples/scenarios/`: `scripts/build.sh` builds every `.cpp` there into `build/scenarios/<name>`.
- The ten other bots of that folder show every action at work, one theme each (see the README); [`docs/PACKETS.md`](PACKETS.md) gives the conditions under which the server accepts each packet.
- `bot_spawn_monster`, `bot_drop_item_code`, `bot_set_gold`, `bot_teleport` and `bot_warp_to_level` change the world directly, which makes tests short; a bot that should play like a player leaves them out.
- For a bot without the harness, with its own path planning, see [`examples/simple_bot.cpp`](../examples/simple_bot.cpp).
