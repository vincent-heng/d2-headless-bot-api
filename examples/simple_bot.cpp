// Example bot for d2-headless-bot-api. It hosts an in-process Redivivus server, connects a raw loopback
// client with a character loaded from a .d2s save, and runs one of seven tasks:
//   BOT_STAGE=A (default): walk to Blood Moor, spawn a Fallen next to the character, kill it.
//   BOT_STAGE=B: walk to Blood Moor, explore it and kill the first natural monster.
//   BOT_STAGE=P: in town, drink a belt health potion and check that it is consumed.
//   BOT_STAGE=L: drop one item of each quality at the character's feet, pick them up with packet 0x16 and
//   check in the bags that each picked item keeps its quality (what the replay recorder turns into loot events).
//   BOT_STAGE=R: runs. Explore Blood Moor and kill BOT_KILLS monsters (default 10), leave the game, join a
//   new game with the same character (saved on leave, loaded on join: experience and level carry over) and
//   kill BOT_KILLS monsters again, BOT_RUNS times in all (default 2). The monsters of a game do not come
//   back, so a new game is how a run starts over.
//   BOT_STAGE=K: a real loot run. Explore Blood Moor, kill monsters and pick up what they drop (gold and items)
//   with packet 0x16, until BOT_ITEMS items (default 2) and BOT_GOLD piles of gold (default 1) are picked up. When Blood Moor has no monster left
//   to find, the bot leaves and joins a new game (another seed), up to BOT_RUNS games (default 6).
//   BOT_STAGE=M: exercise the world-changing calls (life and mana, gold, teleport, level warp, chests and
//   monsters spawned and removed) and check each result with the reads.
// Environment: D2_MPQ_DIR (your own 1.14d game folder), BOT_D2S (save file), BOT_SEED (map seed),
// BOT_SEEDS (stage R and K: one map seed per game, comma separated; default BOT_SEED + 1000 per game after the first),
// BOT_PORT (default 4123), BOT_FPS and BOT_PUMP_MS (faster than real time, docs/SPEED.md),
// BOT_MAP=1 (print the collision map around the spawn), BOT_DUMP_STATE=1 (print every read once).
// The bot reads its state in-process (bot_api.h) and acts only through client packets.
#include "simple_bot.h"

#include <redivivus/server.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "bot_api.h"
#include "pathing.h"

// Packet size table of the engine's client-side stream parser (D2Net), used to split the server's stream.
namespace D2Net::Game::Server {
size_t NET_D2GS_CLIENT_GetIncomingPacketSizeFromTableAndVariableSize(char* pBytes, size_t nSize, int* pExpected);
}

namespace {

const uint32_t kJoinHash = 0x5eed1234u;  // any value: validateJoin below only compares it with itself
const int kTicksPerSecond = 25;          // the bot steps about twice per frame; budgets are in steps
const int kLevelTown = 1, kLevelBloodMoor = 2, kClassFallen = 19;

enum Step { S_CREATE, S_CONNECT, S_LOGON, S_WAIT_LOAD, S_SETTLE, S_WALK, S_SEEK, S_FIGHT, S_POTION, S_MOD, S_LOOT, S_PICK, S_LEAVE };

struct Bot {
    rd_server* server = nullptr;
    const SimpleBotObserver* observer = nullptr;
    uint16_t port = 4123;
    char stage = 'A';
    Step step = S_CREATE;
    int ticks = 0, stepTicks = 0, sock = -1;
    rd_game_id game = 0;
    std::vector<uint8_t> in, save;
    bool greeted = false;
    char charName[17] = {}, gameName[16] = {};
    uint8_t charClass = 0;
    rd_request_id loadReq = 0;
    bool loadPending = false, entered = false, left = false;
    int exitCode = 1, sendFailures = 0;
    uint32_t target = 0, xp0 = 0, potion = 0;
    int level0 = 0, steps = 0;
    bool attacked = false, swung = false;
    int lastAttack = 0;
    int fightX = 0, fightY = 0, fightStill = 0;  // own position in S_FIGHT, and steps without moving
    int runs = 1, run = 1, killsPerRun = 1, runKills = 0;  // S_FIGHT counts kills; stage R repeats the task per game
    uint32_t runXpEnd = 0;                                 // experience when the previous run ended (stage R)
    std::vector<uint32_t> ignored;               // targets given up on (unreachable), skipped by S_SEEK
    int lastx = 0, lasty = 0, stuck = 0, noPath = 0, goalIdx = 0;
    int observedFrame = -1;
    int modStep = 0, modX = 0, modY = 0, modLevel = 0;  // S_MOD: sub-step, and values kept between sub-steps
    uint32_t modGuid = 0;
    int lootStep = 0, lootWait = 0, lootPicked = 0;  // S_LOOT
    int itemsGoal = 2, goldGoal = 1, itemsPicked = 0, goldPicked = 0, goldPiles = 0, pickGold0 = 0;  // stage K, S_PICK
    char pickName[64] = {}, pickCode[5] = {};
    std::vector<uint32_t> seeds;  // stage R and K: the map seed of each game
    uint32_t lootTarget = 0;
    int lootTargetQuality = 0;
    std::vector<uint32_t> lootTried;
};
Bot H;

void sendBytes(const uint8_t* p, size_t n) {
    if (send(H.sock, p, n, 0) != (ssize_t)n) {
        perror("send");
        H.sendFailures++;
    }
}
void next(Step s) {
    H.step = s;
    H.stepTicks = 0;
}
int fail(const char* why) {
    printf("[bot] FAIL: %s\n", why);
    H.exitCode = 1;
    return 1;
}
long dist2(int ax, int ay, int bx, int by) { return (long)(ax - bx) * (ax - bx) + (long)(ay - by) * (ay - by); }

// Plans over the live collision grid around (px, py) and returns a waypoint towards (gx, gy).
// `skip` > 0 picks a closer waypoint when the bot is stuck, to slide along the obstacle.
bool planStep(int px, int py, int gx, int gy, int skip, int* tx, int* ty) {
    enum { N = 260 };
    static uint8_t cells[N * N];
    const int x0 = px - N / 2, y0 = py - N / 2;
    if (!bot_collision(H.gameName, H.charName, x0, y0, N, N, cells)) return false;
    const int lookahead = 14 - skip * 4 > 3 ? 14 - skip * 4 : 3;
    int wx = 0, wy = 0;
    if (!path_next_waypoint(cells, N, gx - x0, gy - y0, lookahead, &wx, &wy)) return false;
    *tx = x0 + wx;
    *ty = y0 + wy;
    return true;
}

// Moves towards a goal: tracks progress, reports obstacles, plans a waypoint and sends the move.
// Returns false when no path was found.
bool walkTowards(const BotSelf& me, int gx, int gy) {
    if (me.x == H.lastx && me.y == H.lasty) H.stuck++;
    else H.stuck = 0;
    H.lastx = me.x;
    H.lasty = me.y;
    if (H.stuck == 5) printf("[bot] OBSTACLE: no progress at (%d,%d) heading to (%d,%d)\n", me.x, me.y, gx, gy);
    int tx = 0, ty = 0;
    if (!planStep(me.x, me.y, gx, gy, H.stuck / 5, &tx, &ty)) return false;
    bot_move_to(tx, ty);
    return true;
}

// The server's stream is only drained: the bot reads its state in-process, not from packets.
void pump() {
    uint8_t buf[4096];
    for (;;) {
        const ssize_t n = recv(H.sock, buf, sizeof buf, 0);
        if (n <= 0) break;
        H.in.insert(H.in.end(), buf, buf + n);
    }
    if (!H.greeted) {  // the server opens the stream with a 2-byte greeting
        if (H.in.size() < 2) return;
        H.in.erase(H.in.begin(), H.in.begin() + 2);
        H.greeted = true;
    }
    while (!H.in.empty()) {
        int sz = 0;
        if (!D2Net::Game::Server::NET_D2GS_CLIENT_GetIncomingPacketSizeFromTableAndVariableSize((char*)H.in.data(), H.in.size(), &sz) || sz <= 0) break;
        if ((size_t)sz > H.in.size()) break;
        H.in.erase(H.in.begin(), H.in.begin() + sz);
    }
}

int32_t RD_CALL validateJoin(void*, const rd_join_request* req, rd_join_grant* grant) {
    if (req->game_id != H.game || req->game_hash != kJoinHash || strcmp(req->char_name, H.charName) != 0) return 0;
    snprintf(grant->account_name, sizeof grant->account_name, "examplebot");
    return 1;
}
void RD_CALL loadCharacter(void*, const rd_character_request* req) {
    H.loadReq = req->request_id;
    H.loadPending = true;
}
// The engine saves the character when it leaves a game; the next join loads that save, so the character
// keeps its experience, level and items from one game to the next (stage R checks it).
void RD_CALL saveCharacter(void*, const rd_character_save* s) {
    if (s->data && s->size > 0x30 && strcmp(s->char_name, H.charName) == 0) H.save.assign(s->data, s->data + s->size);
}
void RD_CALL onEnter(void*, const rd_player_info*) { H.entered = true; }
void RD_CALL onLeave(void*, const rd_player_info*) { H.left = true; }

void leaveGame() {
    const uint8_t quit = 0x69;
    sendBytes(&quit, 1);
    next(S_LEAVE);
}

// Stage R: closes the finished game and prepares the next one. The state of the run is reset; the character
// (H.save) is kept, as the engine saved it on leave.
void startNextRun() {
    if (H.sock >= 0) close(H.sock);
    H.sock = -1;
    rd_game_close(H.server, H.game);
    H.run++;
    H.exitCode = 1;  // success only once the last run is done
    H.in.clear();
    H.greeted = H.entered = H.left = H.attacked = H.swung = false;
    H.target = 0;
    H.runKills = 0;
    H.lootTarget = 0;
    H.lootTried.clear();
    H.ignored.clear();
    H.goalIdx = H.steps = H.stuck = H.noPath = 0;
    H.lastx = H.lasty = 0;
    H.observedFrame = -1;
    next(S_CREATE);
}

void printSpawnInfo(const BotSelf& me) {
    printf("[bot] self pos=(%d,%d) life=%d/%d level=%d xp=%u\n", me.x, me.y, me.life, me.maxlife, me.level, me.xp);
    printf("[bot] level id=%d, skill 0 (Attack) town flag=%d\n", bot_level_id(H.gameName, H.charName), bot_skill_town(0));
    // Skills the character can use: hard points or a bonus (the Sorceress and Necromancer start with one
    // level of Fire Bolt or Raise Skeleton from their staff or wand).
    BotSkill skills[64];
    const int nSkills = bot_skills(H.gameName, H.charName, skills, 64);
    for (int i = 0; i < nSkills; i++)
        if (skills[i].level + skills[i].bonus > 0)
            printf("[bot] skill id=%d points=%d bonus=%d\n", skills[i].id, skills[i].level, skills[i].bonus);
    bot_dump_levels(H.gameName, H.charName);
    uint32_t seedLow = 0, seedHigh = 0;
    int wx = 0, wy = 0, bx = 0, by = 0;
    bot_game_seed(H.gameName, &seedLow, &seedHigh);
    bot_level_point(H.gameName, H.charName, kLevelTown, BOT_POINT_FIRST_WARP, &wx, &wy);
    bot_level_point(H.gameName, H.charName, kLevelBloodMoor, BOT_POINT_CENTRE, &bx, &by);
    printf("[run] seed=%u/%u spawn=(%d,%d) townwarp=(%d,%d) bloodmoor_centre=(%d,%d)\n", seedLow, seedHigh, me.x, me.y, wx, wy, bx, by);
    if (getenv("BOT_MAP")) {
        enum { W = 100, Hh = 50 };
        static uint8_t cells[W * Hh];
        bot_collision(H.gameName, H.charName, me.x - W / 2, me.y - Hh / 2, W, Hh, cells);
        for (int j = 0; j < Hh; j++) {
            char line[W + 1];
            for (int i = 0; i < W; i++) line[i] = cells[j * W + i] == 0 ? ' ' : cells[j * W + i] == 1 ? '#' : '.';
            line[W] = 0;
            if (j == Hh / 2) line[W / 2] = '@';
            printf("[map] %s\n", line);
        }
    }
    if (getenv("BOT_DUMP_STATE")) bot_dump_state(H.gameName, H.charName);
}

bool objectNear(uint32_t guid, int* classId) {
    BotObject os[64];
    const int n = bot_objects(H.gameName, H.charName, 60, os, 64);
    for (int i = 0; i < n; i++)
        if (os[i].id == guid) {
            *classId = os[i].classId;
            return true;
        }
    return false;
}

bool monsterNear(uint32_t guid) {
    BotMonster ms[64];
    const int n = bot_monsters(H.gameName, H.charName, 60, ms, 64);
    for (int i = 0; i < n; i++)
        if (ms[i].id == guid) return true;
    return false;
}

// Finds a free cell 20 to 40 units from (px, py) in the loaded rooms, for the teleport.
bool freeCellAway(int px, int py, int* gx, int* gy) {
    enum { N = 81 };
    static uint8_t cells[N * N];
    const int x0 = px - N / 2, y0 = py - N / 2;
    if (!bot_collision(H.gameName, H.charName, x0, y0, N, N, cells)) return false;
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            const long d = dist2(x0 + i, y0 + j, px, py);
            if (cells[j * N + i] == 2 && d >= 20 * 20 && d <= 40 * 40) {
                *gx = x0 + i;
                *gy = y0 + j;
                return true;
            }
        }
    return false;
}

// BOT_STAGE=M: calls each world-changing function, then checks the result with the reads. Each sub-step
// waits a few steps after the previous action. Returns 1 to stop the server (after a failure).
#define MOD_CHECK(cond, why)                  \
    do {                                      \
        if (!(cond)) return fail(why);        \
    } while (0)
int stepMod() {
    if (H.stepTicks < 3) return 0;
    const char* g = H.gameName;
    const char* c = H.charName;
    BotSelf me = {};
    BotStats st = {};
    MOD_CHECK(bot_self(g, c, &me) && bot_stats(g, c, &st), "cannot read the character");
    int classId = 0;
    switch (H.modStep) {
    case 0:  // life and mana
        MOD_CHECK(bot_set_vitals(g, c, -2, 0) == 0, "set_vitals accepted life -2");
        MOD_CHECK(bot_set_vitals(g, c, 1, 0) == 1, "set_vitals refused 1, 0");
        break;
    case 1:
        MOD_CHECK(me.life == 1 && st.mana == 0, "life and mana were not set to 1 and 0");
        MOD_CHECK(bot_set_vitals(g, c, 99999, 99999) == 1, "set_vitals refused the maximum");
        break;
    case 2:  // gold
        MOD_CHECK(me.life == me.maxlife && st.mana == st.maxmana, "life and mana were not clamped to their maximum");
        printf("[mod] vitals OK (life %d/%d, mana %d/%d)\n", me.life, me.maxlife, st.mana, st.maxmana);
        MOD_CHECK(bot_set_gold(g, c, -1) == 0 && bot_set_gold(g, c, 990001) == 0, "set_gold accepted an invalid amount");
        MOD_CHECK(bot_set_gold(g, c, 1234) == 1, "set_gold refused 1234");
        break;
    case 3:  // teleport inside the level
        MOD_CHECK(st.gold == 1234, "gold was not set to 1234");
        printf("[mod] gold OK\n");
        H.modX = me.x;
        H.modY = me.y;
        MOD_CHECK(bot_teleport(g, c, -1, 5) == 0, "teleport accepted a negative coordinate");
        {
            int gx = 0, gy = 0;
            MOD_CHECK(freeCellAway(me.x, me.y, &gx, &gy), "no free cell to teleport to");
            MOD_CHECK(bot_teleport(g, c, gx, gy) == 1, "teleport refused a free cell");
            printf("[mod] teleport (%d,%d) -> (%d,%d)\n", me.x, me.y, gx, gy);
        }
        break;
    case 4:  // chest
        MOD_CHECK(dist2(me.x, me.y, H.modX, H.modY) >= 15 * 15, "the character did not move");
        printf("[mod] teleported to (%d,%d)\n", me.x, me.y);
        MOD_CHECK(bot_spawn_object(g, c, 0, 6, 0) == 0 && bot_spawn_object(g, c, 0x23d, 6, 0) == 0, "spawn_object accepted a bad class");
        H.modGuid = bot_spawn_object(g, c, BOT_OBJECT_CHEST, 6, 0);
        MOD_CHECK(H.modGuid != 0, "spawn_object returned 0");
        break;
    case 5:
        MOD_CHECK(objectNear(H.modGuid, &classId) && classId == BOT_OBJECT_CHEST, "the spawned chest is not in the object list");
        printf("[mod] chest spawned, guid=%u\n", H.modGuid);
        MOD_CHECK(bot_remove_object(g, c, H.modGuid) == 1, "remove_object refused the chest");
        break;
    case 6:  // level warp
        MOD_CHECK(!objectNear(H.modGuid, &classId), "the chest is still there after remove_object");
        MOD_CHECK(bot_remove_object(g, c, H.modGuid) == 0, "remove_object found the chest twice");
        printf("[mod] chest removed\n");
        MOD_CHECK(bot_warp_to_level(g, c, 0) == 0 && bot_warp_to_level(g, c, 999) == 0, "warp accepted a bad level");
        MOD_CHECK(bot_warp_to_level(g, c, 40) == 0, "warp accepted a level of another act");
        // The teleport above may have crossed from the town into Blood Moor, so warp to the other one.
        H.modLevel = bot_level_id(g, c);
        MOD_CHECK(H.modLevel == kLevelTown || H.modLevel == kLevelBloodMoor, "the character is not in town or Blood Moor");
        H.modX = me.x;
        H.modY = me.y;
        MOD_CHECK(bot_warp_to_level(g, c, H.modLevel == kLevelTown ? kLevelBloodMoor : kLevelTown) == 1, "warp refused");
        break;
    case 7:  // monster
        MOD_CHECK(bot_level_id(g, c) == (H.modLevel == kLevelTown ? kLevelBloodMoor : kLevelTown), "not in the other level after the warp");
        MOD_CHECK(dist2(me.x, me.y, H.modX, H.modY) >= 5 * 5, "the warp did not move the character");
        printf("[mod] warped from level %d to level %d at (%d,%d)\n", H.modLevel, bot_level_id(g, c), me.x, me.y);
        H.modGuid = bot_spawn_monster(g, c, kClassFallen, 6, 0);
        MOD_CHECK(H.modGuid != 0, "spawn_monster returned 0");
        break;
    case 8:
        MOD_CHECK(monsterNear(H.modGuid), "the spawned monster is not in the monster list");
        MOD_CHECK(bot_remove_monster(g, c, H.modGuid) == 1, "remove_monster refused the monster");
        break;
    case 9:
        MOD_CHECK(!monsterNear(H.modGuid), "the monster is still there after remove_monster");
        MOD_CHECK(bot_remove_monster(g, c, H.modGuid) == 0, "remove_monster found the monster twice");
        printf("[mod] monster spawned and removed\n");
        MOD_CHECK(bot_warp_to_level(g, c, H.modLevel) == 1, "warp back refused");
        break;
    default:
        MOD_CHECK(bot_level_id(g, c) == H.modLevel, "not back in the first level");
        printf("[mod] all checks passed\n");
        H.exitCode = 0;
        leaveGame();
        return 0;
    }
    H.modStep++;
    H.stepTicks = 0;
    return 0;
}
#undef MOD_CHECK

// BOT_STAGE=L. Step 0 drops one item of each quality, step 1 lists the ground, step 2 picks the items up one
// by one: send 0x16, wait up to 4 seconds for the item to show up in the bags with the same quality. An item
// that does not fit stays on the ground and is skipped. At least 3 items must be picked up.
int stepLoot() {
    const char* g = H.gameName;
    const char* c = H.charName;
    switch (H.lootStep) {
    case 0: {
        if (H.stepTicks < 3) return 0;
        int made = 0;
        for (int q = 1; q <= 8; q++) made += bot_drop_item(g, c, q) != 0;
        printf("[loot] dropped %d of 8 items\n", made);
        if (made < 4) return fail("bot_drop_item made fewer than 4 items");
        H.lootStep = 1;
        H.stepTicks = 0;
        return 0;
    }
    case 1: {
        if (H.stepTicks < 10) return 0;
        BotGroundItem gi[32];
        const int n = bot_ground_items(g, c, 40, gi, 32);
        for (int i = 0; i < n; i++) printf("[loot] on the ground: code=%s quality=%d name=\"%s\"\n", gi[i].code, gi[i].quality, gi[i].name);
        if (n < 4) return fail("fewer than 4 items on the ground");
        H.lootStep = 2;
        H.stepTicks = 0;
        return 0;
    }
    default: {
        BotGroundItem gi[32];
        BotItem bag[64];
        if (!H.lootTarget) {  // choose the next item
            const int n = bot_ground_items(g, c, 40, gi, 32);
            for (int i = 0; i < n && !H.lootTarget; i++)
                if (std::find(H.lootTried.begin(), H.lootTried.end(), gi[i].id) == H.lootTried.end()) {
                    H.lootTarget = gi[i].id;
                    H.lootTargetQuality = gi[i].quality;
                    H.lootTried.push_back(gi[i].id);
                }
            if (!H.lootTarget) {  // nothing left to try
                printf("[loot] picked up %d items\n", H.lootPicked);
                if (H.lootPicked < 3) return fail("fewer than 3 items were picked up");
                H.exitCode = 0;
                leaveGame();
                return 0;
            }
            bot_pickup_item(H.lootTarget);
            H.stepTicks = 0;
            return 0;
        }
        const int n = bot_items(g, c, bag, 64);
        for (int i = 0; i < n; i++)
            if (bag[i].id == H.lootTarget) {
                printf("[loot] picked up quality %d (code %s) name=\"%s\"\n", bag[i].quality, bag[i].code, bag[i].name);
                if (bag[i].quality != H.lootTargetQuality) return fail("the quality changed between the ground and the bags");
                H.lootPicked++;
                H.lootTarget = 0;
                H.stepTicks = 0;
                return 0;
            }
        if (H.stepTicks > kTicksPerSecond * 8) {  // about 4 seconds
            printf("[loot] not picked up: quality %d (no room?)\n", H.lootTargetQuality);
            H.lootTarget = 0;
            H.stepTicks = 0;
        }
        return 0;
    }
    }
}

// Stage K: after a kill, picks up the gold and items lying around, one at a time (packet 0x16: the character
// walks to the item). An item counts as picked up when it left the ground and is in the bags (gold: when the
// gold stat rose). Returns 1 to stop the server.
int stepPick() {
    const char* g = H.gameName;
    const char* c = H.charName;
    if (H.stepTicks < kTicksPerSecond) return 0;  // let the drops land
    BotGroundItem gi[32];
    const int n = bot_ground_items(g, c, 40, gi, 32);
    BotStats st = {};
    bot_stats(g, c, &st);
    if (H.lootTarget) {
        bool onGround = false;
        for (int i = 0; i < n; i++) onGround = onGround || gi[i].id == H.lootTarget;
        if (onGround && H.stepTicks < kTicksPerSecond * 8) return 0;  // still walking to it
        if (onGround) {
            printf("[pick] could not pick up %s\n", H.pickName);
        } else if (H.lootTargetQuality == 0) {  // gold
            printf("[pick] picked up %d gold (%d -> %d)\n", st.gold - H.pickGold0, H.pickGold0, st.gold);
            H.goldPicked += st.gold - H.pickGold0;
            H.goldPiles++;
        } else {
            BotItem bag[64];
            const int bn = bot_items(g, c, bag, 64);
            bool inBag = false;
            for (int i = 0; i < bn; i++) inBag = inBag || bag[i].id == H.lootTarget;
            if (!inBag) return fail("an item left the ground but is not in the bags");
            H.itemsPicked++;
            printf("[pick] picked up item %d of %d: quality %d, code %s, name=\"%s\"\n", H.itemsPicked, H.itemsGoal, H.lootTargetQuality, H.pickCode, H.pickName);
        }
        H.lootTarget = 0;
        H.stepTicks = kTicksPerSecond;
        if (H.itemsPicked >= H.itemsGoal && H.goldPiles >= H.goldGoal) {
            printf("[pick] goal reached: %d items and %d gold in %d kills\n", H.itemsPicked, H.goldPicked, H.runKills);
            H.runs = H.run;  // the last game: the server stops once the bot has left
            H.exitCode = 0;
            leaveGame();
            return 0;
        }
        return 0;
    }
    for (int i = 0; i < n; i++) {
        if (std::find(H.lootTried.begin(), H.lootTried.end(), gi[i].id) != H.lootTried.end()) continue;
        H.lootTried.push_back(gi[i].id);
        H.lootTarget = gi[i].id;
        const bool isGold = strcmp(gi[i].code, "gld") == 0;
        H.lootTargetQuality = isGold ? 0 : (gi[i].quality > 0 ? gi[i].quality : 2);
        H.pickGold0 = st.gold;
        snprintf(H.pickName, sizeof H.pickName, "%s", isGold ? "gold" : gi[i].name);
        snprintf(H.pickCode, sizeof H.pickCode, "%s", gi[i].code);
        printf("[pick] going for %s (code %s, quality %d)\n", H.pickName, gi[i].code, gi[i].quality);
        bot_pickup_item(gi[i].id);
        H.stepTicks = kTicksPerSecond;
        return 0;
    }
    next(S_SEEK);  // nothing left to pick up
    return 0;
}

// One bot step (about two per engine frame). Returns 1 to stop the server.
int32_t botStep() {
    H.ticks++;
    H.stepTicks++;
    const int budget = H.stage == 'R' || H.stage == 'K' ? kTicksPerSecond * 600 * H.runs : H.stage == 'B' ? kTicksPerSecond * 240 : kTicksPerSecond * 120;
    if (H.ticks > budget) return fail("timeout");
    if (H.loadPending) {
        H.loadPending = false;
        if (rd_character_deliver(H.server, H.loadReq, H.save.data(), (uint32_t)H.save.size()) != RD_OK) return fail("character delivery");
    }
    if (H.sock >= 0) pump();
    BotSelf me = {};
    switch (H.step) {
    case S_CREATE: {
        if (const char* seed = getenv("BOT_SEED")) {
            uint32_t s = (uint32_t)strtoul(seed, nullptr, 0);
            if (H.stage == 'R' || H.stage == 'K') s = (size_t)H.run <= H.seeds.size() ? H.seeds[H.run - 1] : s + 1000u * (uint32_t)(H.run - 1);
            bot_set_seed(s);
            if (H.stage == 'R' || H.stage == 'K') printf("[run] game %d uses map seed %u\n", H.run, s);
        }
        rd_game_params p = {};
        snprintf(H.gameName, sizeof H.gameName, H.runs > 1 ? "examplegame%d" : "examplegame", H.run);
        p.name = H.gameName;
        p.expansion = 1;
        if (rd_game_create(H.server, &p, &H.game) != RD_OK) return fail("game create");
        next(S_CONNECT);
        break;
    }
    case S_CONNECT: {
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons(H.port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        H.sock = socket(AF_INET, SOCK_STREAM, 0);
        if (H.sock < 0 || connect(H.sock, (sockaddr*)&a, sizeof a) != 0) {
            perror("connect");
            return fail("cannot connect to the server");
        }
        int one = 1;
        setsockopt(H.sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        fcntl(H.sock, F_SETFL, fcntl(H.sock, F_GETFL) | O_NONBLOCK);
        next(S_LOGON);
        break;
    }
    case S_LOGON:  // 0x68 game logon: hash, game id, class, version 0x0e, character name at 0x15
        if (H.stepTicks == 5) {
            uint8_t a[37] = {0x68};
            memcpy(a + 1, &kJoinHash, 4);
            a[5] = (uint8_t)H.game;
            a[6] = (uint8_t)(H.game >> 8);
            a[7] = H.charClass;
            a[8] = 0x0e;
            memcpy(a + 0x15, H.charName, strlen(H.charName));
            sendBytes(a, sizeof a);
            next(S_WAIT_LOAD);
        }
        break;
    case S_WAIT_LOAD:  // 0x6b enter game, once the character was delivered
        if (H.stepTicks == kTicksPerSecond) {
            const uint8_t enter = 0x6b;
            sendBytes(&enter, 1);
            next(S_SETTLE);
        }
        break;
    case S_SETTLE:
        if (H.entered && H.stepTicks > kTicksPerSecond && bot_self(H.gameName, H.charName, &me)) {
            H.xp0 = me.xp;
            H.level0 = me.level;
            if (me.life <= 0 || me.maxlife <= 0) return fail("life is not > 0 after load");
            printSpawnInfo(me);
            if (H.stage == 'R' || H.stage == 'K') {
                printf("[run] run %d/%d: joined game %s, character level %d, xp %u\n", H.run, H.runs, H.gameName, me.level, me.xp);
                if (H.run > 1 && me.xp != H.runXpEnd) return fail("the character did not keep its experience from the previous game");
                if (bot_level_id(H.gameName, H.charName) != kLevelTown) return fail("a new game does not start in town");
            }
            next(H.stage == 'P' ? S_POTION : H.stage == 'M' ? S_MOD : H.stage == 'L' ? S_LOOT : S_WALK);  // stages A, B and R walk to Blood Moor
        }
        break;
    case S_WALK: {  // goal: centre of Blood Moor, from the level table loaded with the map
        if (!bot_self(H.gameName, H.charName, &me)) break;
        const int lvl = bot_level_id(H.gameName, H.charName);
        if (lvl == kLevelBloodMoor) {
            printf("[bot] entered Blood Moor at (%d,%d)\n", me.x, me.y);
            if (H.stage == 'A') {
                H.target = bot_spawn_monster(H.gameName, H.charName, kClassFallen, 6, 0);
                printf("[bot] spawned Fallen guid=%u\n", H.target);
                if (!H.target) return fail("spawn");
                BotMonsterInfo mi;
                if (bot_monster_info(H.gameName, H.charName, H.target, &mi))
                    printf("[bot] spawned monster class=%d align=%d npc=%d level=%d\n", mi.classId, mi.alignment, mi.npc, mi.level);
            }
            next(S_SEEK);
            break;
        }
        if (H.stepTicks % 8 == 1) {
            int gx = 0, gy = 0;
            if (!bot_level_point(H.gameName, H.charName, kLevelBloodMoor, BOT_POINT_CENTRE, &gx, &gy)) return fail("no Blood Moor level");
            if (!walkTowards(me, gx, gy)) {  // short hop; the position is checked again on the next round
                if (++H.noPath % 10 == 1) printf("[bot] no path from (%d,%d)\n", me.x, me.y);
                bot_move_to(me.x + (gx > me.x ? 6 : -6), me.y + (gy > me.y ? 6 : -6));
            }
        }
        if (H.stepTicks % 50 == 0) printf("[bot] walking, pos=(%d,%d) level=%d\n", me.x, me.y, lvl);
        break;
    }
    case S_SEEK: {
        BotMonster ms[32];
        if (!bot_self(H.gameName, H.charName, &me)) break;
        if (bot_level_id(H.gameName, H.charName) != kLevelBloodMoor) break;  // never engage in town (no attacks, NPCs)
        const int n = bot_monsters(H.gameName, H.charName, H.stage == 'A' ? 30 : 60, ms, 32);
        int best = -1;
        long bestDist = 0;
        for (int i = 0; i < n; i++) {
            if (ms[i].life <= 0 || ms[i].mode == 0 || ms[i].mode == 12) continue;
            if (H.stage == 'A' && ms[i].id != H.target) continue;
            if (std::find(H.ignored.begin(), H.ignored.end(), ms[i].id) != H.ignored.end()) continue;
            BotMonsterInfo mi;  // town NPCs are monsters too, and can stand next to the town exit
            if (!bot_monster_info(H.gameName, H.charName, ms[i].id, &mi) || mi.npc || mi.alignment != 0) continue;
            const long d = dist2(ms[i].x, ms[i].y, me.x, me.y);
            if (best < 0 || d < bestDist) { bestDist = d; best = i; }
        }
        if (best >= 0) {
            const BotMonster& m = ms[best];
            H.target = m.id;
            int lo = 0, hi = 0;
            if (bot_monster_hp_range(m.type, &lo, &hi))
                printf("[bot] life check: raw=%d raw>>8=%d maxlife=%d MonStats.txt HP (Normal) min=%d max=%d\n", m.lifeRaw, m.life, m.maxlife, lo, hi);
            printf("[bot] target id=%u type=%d pos=(%d,%d) life=%d, self=(%d,%d)\n", m.id, m.type, m.x, m.y, m.life, me.x, me.y);
            H.attacked = H.swung = false;
            H.fightX = me.x;
            H.fightY = me.y;
            H.fightStill = 0;
            next(S_FIGHT);
            break;
        }
        if (H.stage == 'K' && H.stepTicks > kTicksPerSecond * 100) {  // nothing left to find in this game
            printf("[run] run %d/%d: no monster left to find, %d items so far\n", H.run, H.runs, H.itemsPicked);
            H.runXpEnd = me.xp;
            H.exitCode = H.run < H.runs ? 0 : 1;
            if (H.run >= H.runs) printf("[bot] FAIL: not enough items picked up in %d games\n", H.runs);
            leaveGame();
            break;
        }
        if ((H.stage == 'B' || H.stage == 'R' || H.stage == 'K') && H.stepTicks % 8 == 0) {  // explore Blood Moor: its centre, then its four corners
            int gx = 0, gy = 0;
            const int which = H.goalIdx == 0 ? BOT_POINT_CENTRE : BOT_POINT_CORNER_MIN_X_MIN_Y + H.goalIdx - 1;
            if (!bot_level_point(H.gameName, H.charName, kLevelBloodMoor, which, &gx, &gy)) return fail("no Blood Moor level");
            if (dist2(gx, gy, me.x, me.y) < 25 * 25) H.goalIdx = (H.goalIdx + 1) % 5;
            walkTowards(me, gx, gy);
            if (H.stuck >= 10) H.goalIdx = (H.goalIdx + 1) % 5;
            if (++H.steps % 25 == 0) printf("[bot] exploring, pos=(%d,%d) goal=(%d,%d) monsters=%d\n", me.x, me.y, gx, gy, n);
        }
        break;
    }
    case S_FIGHT: {
        BotMonster ms[32];
        if (!bot_self(H.gameName, H.charName, &me)) break;
        const int n = bot_monsters(H.gameName, H.charName, 200, ms, 32);
        const BotMonster* t = nullptr;
        for (int i = 0; i < n; i++)
            if (ms[i].id == H.target) t = &ms[i];
        if (H.attacked && (!t || t->life <= 0 || t->mode == 0 || t->mode == 12)) {
            printf("[bot] target dead (id=%u)\n", H.target);
            printf("[bot] xp before=%u after=%u level %d -> %d\n", H.xp0, me.xp, H.level0, me.level);
            if (H.xp0 >= me.xp) {
                fail("xp did not increase");
                leaveGame();
                break;
            }
            H.xp0 = me.xp;
            H.level0 = me.level;
            if (H.stage == 'K') {  // pick up what the monster dropped, then look for the next one
                H.runKills++;
                next(S_PICK);
                break;
            }
            if (++H.runKills < H.killsPerRun) {  // stage R: the next monster of this game
                printf("[run] run %d/%d: %d of %d kills\n", H.run, H.runs, H.runKills, H.killsPerRun);
                next(S_SEEK);
                break;
            }
            if (H.stage == 'R') {
                H.runXpEnd = me.xp;
                printf("[run] run %d/%d done: %d kills, level %d, xp %u, leaving the game\n", H.run, H.runs, H.runKills, me.level, me.xp);
            }
            H.exitCode = 0;
            leaveGame();
            break;
        }
        // An attack makes the character walk to its target first, but some targets cannot be reached (seen
        // once in 120 runs at x10: a monster 55 cells away that the character never walked towards, until the
        // run timed out). Out of melee range, neither moving nor swinging for about 4 seconds (200 steps at
        // two steps per frame): give up on that target.
        const int mode = bot_self_mode(H.gameName, H.charName);
        if (me.x != H.fightX || me.y != H.fightY || mode == 7 || mode == 8) H.fightStill = 0;
        else H.fightStill++;
        H.fightX = me.x;
        H.fightY = me.y;
        if (t && dist2(t->x, t->y, me.x, me.y) > 3 * 3 && H.fightStill > kTicksPerSecond * 8) {
            printf("[bot] giving up on target id=%u: no progress at distance (%d,%d)\n", H.target, t->x - me.x, t->y - me.y);
            if (H.stage == 'A') return fail("the spawned monster cannot be reached");
            H.ignored.push_back(H.target);
            next(S_SEEK);
            break;
        }
        // Send a new attack only after the previous one produced a swing (own mode 7 or 8) and that swing
        // ended: resending mid-swing restarts it and the hit frame is never reached. Fallback: resend after
        // 100 steps.
        if (mode == 7 || mode == 8) H.swung = true;
        else if (!H.attacked || H.swung || H.stepTicks - H.lastAttack > 100) {
            bot_attack_unit(H.target);
            if (!H.attacked) printf("[bot] attacking id=%u\n", H.target);
            H.attacked = true;
            H.swung = false;
            H.lastAttack = H.stepTicks;
        }
        if (H.stepTicks % 50 == 0 && t)
            printf("[bot] fight: target life=%d mode=%d dist=(%d,%d) self life=%d\n", t->life, t->mode, t->x - me.x, t->y - me.y, me.life);
        break;
    }
    case S_POTION: {  // drink a belt health potion, then check it left the inventory
        BotItem items[64];
        const int n = bot_items(H.gameName, H.charName, items, 64);
        if (!H.potion) {
            for (int i = 0; i < n && !H.potion; i++)
                if (items[i].loc == BIL_BELT && items[i].kind == BIK_HEALTH) H.potion = items[i].id;
            if (!H.potion) return fail("no health potion in the belt");
            printf("[bot] drinking belt potion id=%u (%d items)\n", H.potion, n);
            bot_use_potion(H.potion);
            H.stepTicks = 0;
            break;
        }
        bool present = false;
        for (int i = 0; i < n; i++) present = present || items[i].id == H.potion;
        if (!present) {
            printf("[bot] potion consumed (%d items left)\n", n);
            H.exitCode = 0;
            leaveGame();
        } else if (H.stepTicks > kTicksPerSecond * 4) {
            fail("the potion is still in the inventory");
            leaveGame();
        }
        break;
    }
    case S_MOD:
        if (stepMod()) return 1;
        break;
    case S_LOOT:
        if (stepLoot()) return 1;
        break;
    case S_PICK:
        if (stepPick()) return 1;
        break;
    case S_LEAVE:
        if ((H.stage == 'R' || H.stage == 'K') && H.run < H.runs && H.exitCode == 0) {
            if (H.stepTicks > kTicksPerSecond * 10) return fail("the character did not leave the game");
            if (H.left) startNextRun();
            break;
        }
        if (H.left || H.stepTicks > kTicksPerSecond * 3) return 1;
        break;
    }
    return 0;
}

// Calls the observer once per new engine frame.
void observe() {
    if (!H.observer || !H.observer->on_frame || !H.gameName[0]) return;
    const int f = bot_game_frame(H.gameName);
    if (f < 0 || f == H.observedFrame) return;
    H.observedFrame = f;
    const SimpleBotFrame info = {H.gameName, H.charName, f, (int)H.step, H.step == S_LEAVE, H.run, H.runs};
    H.observer->on_frame(H.observer->user, &info);
}

long wallMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

// Faster than real time (docs/SPEED.md): BOT_FPS = engine frame rate, BOT_PUMP_MS = milliseconds of extra
// server passes per normal pass (both unset = real time). The server loop runs at most one frame per pass
// and sleeps between passes, so passes are repeated here. The bot steps twice per game frame, as in real
// time (about 48 passes/s for 25 frames/s), so its step counters keep their real-time meaning. Pumping
// starts only once the character is set up (S_WALK or later): joining needs real-time passes.
int32_t RD_CALL onTick(void*) {
    static int fps = -1, pumpMs = 0;
    if (fps < 0) {
        fps = getenv("BOT_FPS") ? atoi(getenv("BOT_FPS")) : 0;
        pumpMs = getenv("BOT_PUMP_MS") ? atoi(getenv("BOT_PUMP_MS")) : 0;
        if (fps > 0) bot_set_frame_rate(fps);
    }
    int last = (pumpMs > 0 && H.gameName[0] && H.step >= S_WALK) ? bot_game_frame(H.gameName) : -1;
    int32_t r = botStep();
    observe();
    if (last < 0) return r;
    const long t0 = wallMs();
    bool half = false;
    while (!r && wallMs() - t0 < pumpMs) {
        bot_pump_pass();
        if (H.sock >= 0) pump();
        const int f = bot_game_frame(H.gameName);
        if (f != last) {
            last = f;
            r = botStep();
            half = true;
        } else if (half) {
            half = false;
            r = botStep();
        } else {
            usleep(200);
        }
        observe();
    }
    return r;
}

// Reads the save and the character name and class from its header (offsets 0x14 and 0x28).
bool loadSave(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return false;
    }
    uint8_t b[16384];
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    const uint32_t kMagic = 0xaa55aa55u;
    if (n < 0x30 || memcmp(b, &kMagic, 4) != 0) {
        fprintf(stderr, "%s is not a .d2s save\n", path);
        return false;
    }
    H.save.assign(b, b + n);
    memcpy(H.charName, b + 0x14, 16);
    H.charName[16] = 0;
    H.charClass = b[0x28];
    return true;
}

}  // namespace

int simple_bot_run(const SimpleBotObserver* observer) {
    const char* dir = getenv("D2_MPQ_DIR");
    const char* d2s = getenv("BOT_D2S");
    if (!dir || !d2s) {
        fprintf(stderr, "set D2_MPQ_DIR (your own Diablo II 1.14d folder) and BOT_D2S (a .d2s save)\n");
        return 2;
    }
    H.observer = observer;
    if (const char* s = getenv("BOT_STAGE")) H.stage = s[0];
    if (H.stage != 'A' && H.stage != 'B' && H.stage != 'P' && H.stage != 'M' && H.stage != 'L' && H.stage != 'R' && H.stage != 'K') {
        fprintf(stderr, "BOT_STAGE must be A, B, P, M, L, R or K\n");
        return 2;
    }
    if (H.stage == 'R' || H.stage == 'K') {
        const long runs = getenv("BOT_RUNS") ? strtol(getenv("BOT_RUNS"), nullptr, 10) : (H.stage == 'K' ? 6 : 2);
        if (const char* list = getenv("BOT_SEEDS"))
            for (const char* p = list; *p;) {
                char* end = nullptr;
                H.seeds.push_back((uint32_t)strtoul(p, &end, 0));
                if (end == p) break;
                p = *end == ',' ? end + 1 : end;
            }
        if (const char* goal = getenv("BOT_ITEMS")) H.itemsGoal = (int)strtol(goal, nullptr, 10);
        if (const char* goal = getenv("BOT_GOLD")) H.goldGoal = (int)strtol(goal, nullptr, 10);
        const long kills = getenv("BOT_KILLS") ? strtol(getenv("BOT_KILLS"), nullptr, 10) : 10;
        if (runs < 1 || runs > 20 || kills < 1 || kills > 100) {
            fprintf(stderr, "BOT_RUNS must be 1..20 and BOT_KILLS 1..100\n");
            return 2;
        }
        H.runs = (int)runs;
        H.killsPerRun = (int)kills;
    }
    if (const char* p = getenv("BOT_PORT")) {
        const long port = strtol(p, nullptr, 10);
        if (port < 1 || port > 65535) {
            fprintf(stderr, "BOT_PORT must be 1..65535\n");
            return 2;
        }
        H.port = (uint16_t)port;
    }
    if (!loadSave(d2s)) return 2;
    bot_set_sender(sendBytes);

    rd_server_config cfg;
    rd_server_config_init(&cfg);
    cfg.data_dir = dir;
    cfg.listen_port = H.port;
    cfg.connections_per_ip = -1;
    cfg.raw_stream = 1;
    rd_realm_callbacks realm = {};
    realm.validate_join = validateJoin;
    realm.load_character = loadCharacter;
    realm.save_character = saveCharacter;
    realm.on_player_enter = onEnter;
    realm.on_player_leave = onLeave;
    realm.on_tick = onTick;
    if (rd_server_create(&cfg, &realm, &H.server) != RD_OK) {
        fprintf(stderr, "rd_server_create failed\n");
        return 2;
    }
    rd_server_run(H.server);
    rd_server_destroy(H.server);
    if (H.sendFailures) H.exitCode = 1;
    printf("[bot] exit %d\n", H.exitCode);
    return H.exitCode;
}
