// Example bot for d2-headless-bot-api. It hosts an in-process Redivivus server, connects a raw loopback
// client with a character loaded from a .d2s save, and runs one of three tasks:
//   BOT_STAGE=A (default): walk to Blood Moor, spawn a Fallen next to the character, kill it.
//   BOT_STAGE=B: walk to Blood Moor, explore it and kill the first natural monster.
//   BOT_STAGE=P: in town, drink a belt health potion and check that it is consumed.
// Environment: D2_MPQ_DIR (your own 1.14d game folder), BOT_D2S (save file), BOT_SEED (map seed),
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

enum Step { S_CREATE, S_CONNECT, S_LOGON, S_WAIT_LOAD, S_SETTLE, S_WALK, S_SEEK, S_FIGHT, S_POTION, S_LEAVE };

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
    std::vector<uint32_t> ignored;               // targets given up on (unreachable), skipped by S_SEEK
    int lastx = 0, lasty = 0, stuck = 0, noPath = 0, goalIdx = 0;
    int observedFrame = -1;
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
void RD_CALL saveCharacter(void*, const rd_character_save*) {}
void RD_CALL onEnter(void*, const rd_player_info*) { H.entered = true; }
void RD_CALL onLeave(void*, const rd_player_info*) { H.left = true; }

void leaveGame() {
    const uint8_t quit = 0x69;
    sendBytes(&quit, 1);
    next(S_LEAVE);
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

// One bot step (about two per engine frame). Returns 1 to stop the server.
int32_t botStep() {
    H.ticks++;
    H.stepTicks++;
    const int budget = H.stage == 'B' ? kTicksPerSecond * 240 : kTicksPerSecond * 120;
    if (H.ticks > budget) return fail("timeout");
    if (H.loadPending) {
        H.loadPending = false;
        if (rd_character_deliver(H.server, H.loadReq, H.save.data(), (uint32_t)H.save.size()) != RD_OK) return fail("character delivery");
    }
    if (H.sock >= 0) pump();
    BotSelf me = {};
    switch (H.step) {
    case S_CREATE: {
        if (const char* seed = getenv("BOT_SEED")) bot_set_seed((uint32_t)strtoul(seed, nullptr, 0));
        rd_game_params p = {};
        snprintf(H.gameName, sizeof H.gameName, "examplegame");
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
            next(H.stage == 'P' ? S_POTION : S_WALK);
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
        if (H.stage == 'B' && H.stepTicks % 8 == 0) {  // explore Blood Moor: its centre, then its four corners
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
            if (H.xp0 < me.xp) H.exitCode = 0;
            else fail("xp did not increase");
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
    case S_LEAVE:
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
    const SimpleBotFrame info = {H.gameName, H.charName, f, (int)H.step, H.step == S_LEAVE};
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
    if (H.stage != 'A' && H.stage != 'B' && H.stage != 'P') {
        fprintf(stderr, "BOT_STAGE must be A, B or P\n");
        return 2;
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
