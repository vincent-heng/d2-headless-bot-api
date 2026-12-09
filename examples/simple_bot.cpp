// Simple example bot for the d2-headless-bot-api: it walks and kills one monster.
// Host: in-process Redivivus server, loopback raw client, character loaded from a .d2s save.
// Stage A (RD_STAGE=A, default): the bot walks to Blood Moor, a Fallen is spawned next to it and it kills it.
// Stage B (RD_STAGE=B): the bot walks to Blood Moor, explores and kills the first natural monster.
// Run: D2_MPQ_DIR=<1.14d dir> RD_D2S=saves/Barbarian.d2s ./simple_bot     (env: RD_SEED, RD_MAP=1, RD_G0DUMP=1)
#include <redivivus/server.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "bot_api.h"

namespace D2Net::Game::Server {
size_t NET_D2GS_CLIENT_GetIncomingPacketSizeFromTableAndVariableSize(char* pBytes, size_t nSize, int* pExpected);
}

static const uint32_t kHash = 0x5eed1234u;
static uint16_t kPort = 4123;  // override with RD_PORT
enum Step { S_CREATE, S_CONNECT, S_LOGON, S_WAIT_LOAD, S_SETTLE, S_WALK, S_SEEK, S_FIGHT, S_LEAVE };

static struct {
    rd_server* server = nullptr;
    Step step = S_CREATE;
    int ticks = 0, stepTicks = 0, sock = -1;
    rd_game_id game = 0;
    std::vector<uint8_t> in, save;
    size_t greeted = 0;
    char charName[17] = {}, gameName[16] = {};
    uint8_t charClass = 0;
    rd_request_id loadReq = 0;
    bool loadPending = false, entered = false, left = false;
    int exitCode = 1, fails = 0;
    char stage = 'A';
    uint32_t target = 0, xp0 = 0;
    int level0 = 0, sx = 0, sy = 0, hx = 0, hy = 0, steps = 0, fightTicks = 0;
    bool seen = false, attacked = false, swung = false;
    int lastAttack = 0;
    int lastx = 0, lasty = 0, stuck = 0, noPath = 0, goalIdx = 0;
} H;

static void sendBytes(const uint8_t* p, size_t n) { if (send(H.sock, p, n, 0) != (ssize_t)n) { perror("send"); H.fails++; } }
static void next(Step s) { H.step = s; H.stepTicks = 0; }
static void fail(const char* why) { printf("[bot] FAIL: %s\n", why); H.exitCode = 1; }


// Breadth-first search over the live collision grid (bot_collision). Cells need one free cell of clearance.
// Picks the reachable free cell closest to the goal and returns a waypoint ~14 cells along the path to it.
// `skip` > 0 picks a closer waypoint when the bot is stuck, to try to slide along the obstacle.
static bool planStep(int px, int py, int gx, int gy, int skip, int* tx, int* ty) {
    enum { N = 260 };
    static uint8_t cell[N * N];
    static int parent[N * N];
    static int queue[N * N];
    const int x0 = px - N / 2, y0 = py - N / 2;
    if (!bot_collision(H.gameName, H.charName, x0, y0, N, N, cell)) return false;
    auto ok = [&](int i, int j) {
        if (i < 1 || j < 1 || i >= N - 1 || j >= N - 1) return false;
        for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) if (cell[(j + dj) * N + i + di] != 2) return false;
        return true;
    };
    for (int k = 0; k < N * N; k++) parent[k] = -2;
    const int s = (N / 2) * N + N / 2;
    int qh = 0, qt = 0, best = s;
    long bestd = 1L << 60;
    queue[qt++] = s; parent[s] = -1;
    while (qh < qt) {
        const int cur = queue[qh++], ci = cur % N, cj = cur / N;
        const long dx = x0 + ci - gx, dy = y0 + cj - gy, d = dx * dx + dy * dy;
        if (d < bestd) { bestd = d; best = cur; }
        for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
            if (!di && !dj) continue;
            const int ni = ci + di, nj = cj + dj, nx = nj * N + ni;
            if (!ok(ni, nj) || parent[nx] != -2) continue;
            if (di && dj && (!ok(ci + di, cj) || !ok(ci, cj + dj))) continue;  // no corner cutting
            parent[nx] = cur; queue[qt++] = nx;
        }
    }
    if (best == s) return false;
    int path[N * N], len = 0;
    for (int c = best; c != -1; c = parent[c]) path[len++] = c;  // goal ... start
    int idx = len - 1 - (14 - skip * 4 > 3 ? 14 - skip * 4 : 3);
    if (idx < 0) idx = 0;
    *tx = x0 + path[idx] % N; *ty = y0 + path[idx] / N;
    return true;
}
static void pump() {
    uint8_t buf[4096];
    for (;;) { ssize_t n = recv(H.sock, buf, sizeof buf, 0); if (n > 0) H.in.insert(H.in.end(), buf, buf + n); else break; }
    if (!H.greeted) {
        if (H.in.size() < 2) return;
        H.in.erase(H.in.begin(), H.in.begin() + 2);
        H.greeted = 1;
    }
    for (;;) {  // packets are only drained (state comes from in-process perception)
        int sz = 0;
        if (H.in.empty()) break;
        if (!D2Net::Game::Server::NET_D2GS_CLIENT_GetIncomingPacketSizeFromTableAndVariableSize((char*)H.in.data(), H.in.size(), &sz) || sz <= 0) break;
        if ((size_t)sz > H.in.size()) break;
        H.in.erase(H.in.begin(), H.in.begin() + sz);
    }
}

static int32_t RD_CALL validateJoin(void*, const rd_join_request* req, rd_join_grant* grant) {
    if (req->game_id != H.game || req->game_hash != kHash || strcmp(req->char_name, H.charName) != 0) return 0;
    strcpy(grant->account_name, "testaccount");
    return 1;
}
static void RD_CALL loadCharacter(void*, const rd_character_request* req) { H.loadReq = req->request_id; H.loadPending = true; }
static void RD_CALL saveCharacter(void*, const rd_character_save*) {}
static void RD_CALL onEnter(void*, const rd_player_info*) { H.entered = true; }
static void RD_CALL onLeave(void*, const rd_player_info*) { H.left = true; }

static int32_t botStep() {
    H.ticks++; H.stepTicks++;
    const int budget = H.stage == 'A' ? 25 * 120 : 25 * 240;
    if (H.ticks > budget) { fail("timeout"); return 1; }
    if (H.loadPending) {
        H.loadPending = false;
        if (rd_character_deliver(H.server, H.loadReq, H.save.data(), (uint32_t)H.save.size()) != RD_OK) H.fails++;
    }
    if (H.sock >= 0) pump();
    BotSelf me = {};
    switch (H.step) {
    case S_CREATE: {
        if (getenv("RD_SEED")) bot_set_seed((uint32_t)strtoul(getenv("RD_SEED"), nullptr, 0));
        rd_game_params p = {};
        snprintf(H.gameName, sizeof H.gameName, "killgame"); p.name = H.gameName; p.expansion = 1;
        if (rd_game_create(H.server, &p, &H.game) != RD_OK) { fail("game create"); return 1; }
        next(S_CONNECT);
        break;
    }
    case S_CONNECT: {
        sockaddr_in a = {};
        a.sin_family = AF_INET; a.sin_port = htons(kPort); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        H.sock = socket(AF_INET, SOCK_STREAM, 0);
        if (connect(H.sock, (sockaddr*)&a, sizeof a) != 0) { perror("connect"); return 1; }
        int one = 1; setsockopt(H.sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        fcntl(H.sock, F_SETFL, fcntl(H.sock, F_GETFL) | O_NONBLOCK);
        next(S_LOGON);
        break;
    }
    case S_LOGON:
        if (H.stepTicks == 5) {
            uint8_t a[37] = {};
            a[0] = 0x68; memcpy(a + 1, &kHash, 4); a[5] = (uint8_t)H.game; a[6] = (uint8_t)(H.game >> 8);
            a[7] = H.charClass; a[8] = 0x0e; memcpy(a + 0x15, H.charName, strlen(H.charName));
            sendBytes(a, sizeof a);
            next(S_WAIT_LOAD);
        }
        break;
    case S_WAIT_LOAD:
        if (H.stepTicks == 25) { const uint8_t j = 0x6b; sendBytes(&j, 1); next(S_SETTLE); }
        break;
    case S_SETTLE:
        if (H.entered && H.stepTicks > 25 && bot_self(H.gameName, H.charName, &me)) {
            H.xp0 = me.xp; H.level0 = me.level; H.sx = me.x; H.sy = me.y;
            printf("[bot] self pos=(%d,%d) life=%d/%d level=%d xp=%u\n", me.x, me.y, me.life, me.maxlife, me.level, me.xp);
            printf("[bot] level id=%d, skill 0 (Attack) town flag=%d, hp=%d/%d\n", bot_level_id(H.gameName, H.charName), bot_skill_town(0), me.life, me.maxlife);
            if (me.life <= 0 || me.maxlife <= 0) { fail("hitpoints/maxhp not > 0 after load"); return 1; }
            bot_dump_levels(H.gameName, H.charName);
            {
                uint32_t sl = 0, sh = 0; int wx = 0, wy = 0, bx = 0, by = 0;
                bot_game_seed(H.gameName, &sl, &sh);
                bot_level_point(H.gameName, H.charName, 1, 1, &wx, &wy);
                bot_level_point(H.gameName, H.charName, 2, 0, &bx, &by);
                printf("[run] seed=%u/%u spawn=(%d,%d) townwarp=(%d,%d) bloodmoor_centre=(%d,%d)\n", sl, sh, me.x, me.y, wx, wy, bx, by);
                if (getenv("RD_MAP")) {
                    enum { W = 100, Hh = 50 };
                    static uint8_t cells[W * Hh];
                    bot_collision(H.gameName, H.charName, me.x - W / 2, me.y - Hh / 2, W, Hh, cells);
                    for (int j = 0; j < Hh; j++) {
                        char line[W + 1];
                        for (int i = 0; i < W; i++) line[i] = cells[j * W + i] == 0 ? ' ' : cells[j * W + i] == 1 ? '#' : '.';
                        line[W] = 0; line[W / 2] = (j == Hh / 2) ? '@' : line[W / 2];
                        printf("[map] %s\n", line);
                    }
                }
            }
            next(S_WALK);
        }
        break;
    case S_WALK: {  // town exit (4020,4940) is the warp of level 1 (bot_dump_levels), Blood Moor (id 2) starts east of it
        if (!bot_self(H.gameName, H.charName, &me)) break;
        const int lvl = bot_level_id(H.gameName, H.charName);
        if (lvl == 2 && H.stepTicks > 0) {
            printf("[bot] entered Blood Moor at (%d,%d)\n", me.x, me.y);
            if (H.stage == 'A') {
                H.target = bot_spawn_monster(H.gameName, H.charName, 19 /* Fallen */, 6, 0);
                printf("[bot] spawned Fallen guid=%u\n", H.target);
                if (!H.target) { fail("spawn"); return 1; }
                {  // G0 alignment log: hostile Fallen record
                    BotMonsterInfo mi;
                    if (bot_monster_info(H.gameName, H.charName, H.target, &mi))
                        printf("[g0] hostile Fallen class=%d align=%d npc=%d level=%d\n", mi.classId, mi.alignment, mi.npc, mi.level);
                }
            }
            next(S_SEEK);
            break;
        }
        if (H.stepTicks % 8 == 1) {  // goal = centre of Blood Moor from the loaded level table; path over live collision data
            int gx = 0, gy = 0, tx = 0, ty = 0;
            if (!bot_level_point(H.gameName, H.charName, 2, 0, &gx, &gy)) { fail("no Blood Moor level"); return 1; }
            if (me.x == H.lastx && me.y == H.lasty) H.stuck++; else H.stuck = 0;
            H.lastx = me.x; H.lasty = me.y;
            if (H.stuck == 5) printf("[bot] OBSTACLE: no progress at (%d,%d) heading to (%d,%d)\n", me.x, me.y, gx, gy);
            if (!planStep(me.x, me.y, gx, gy, H.stuck / 5, &tx, &ty)) {
                if (++H.noPath % 10 == 1) printf("[bot] no path from (%d,%d)\n", me.x, me.y);
                bot_move_to(me.x + (gx > me.x ? 6 : -6), me.y + (gy > me.y ? 6 : -6));  // short hop, position re-checked next round
            } else bot_move_to(tx, ty);
        }
        if (H.stepTicks % 50 == 0) printf("[bot] walking, pos=(%d,%d) level=%d\n", me.x, me.y, lvl);
        break;
    }
    case S_SEEK: {
        BotMonster ms[32];
        if (!bot_self(H.gameName, H.charName, &me)) break;
        if (bot_level_id(H.gameName, H.charName) != 2) break;  // never engage in town (no attacks, NPCs)
        int n = bot_monsters(H.gameName, H.charName, H.stage == 'A' ? 30 : 60, ms, 32), best = -1, bd = 1 << 30;
        for (int i = 0; i < n; i++) {
            if (ms[i].life <= 0 || ms[i].mode == 0 || ms[i].mode == 12) continue;
            if (H.stage == 'A' && ms[i].id != H.target) continue;
            int d = (ms[i].x - me.x) * (ms[i].x - me.x) + (ms[i].y - me.y) * (ms[i].y - me.y);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            H.target = ms[best].id;
            {
                int lo = 0, hi = 0;
                bot_monster_hp_range(ms[best].type, &lo, &hi);
                printf("[bot] life check: raw=%d raw>>8=%d MonStats.txt HP(normal) min=%d max=%d\n", ms[best].lifeRaw, ms[best].life, lo, hi);
            }
            printf("[bot] target id=%u type=%d pos=(%d,%d) life=%d, self=(%d,%d)\n", ms[best].id, ms[best].type, ms[best].x, ms[best].y, ms[best].life, me.x, me.y);
            next(S_FIGHT);
            break;
        }
        if (H.stage == 'B' && H.stepTicks % 8 == 0) {  // explore Blood Moor: centre, then its corners, planned over live collision
            int gx = 0, gy = 0, tx = 0, ty = 0;
            if (!bot_level_point(H.gameName, H.charName, 2, H.goalIdx == 0 ? 0 : 1 + H.goalIdx, &gx, &gy)) { fail("no Blood Moor level"); return 1; }
            if ((gx - me.x) * (gx - me.x) + (gy - me.y) * (gy - me.y) < 25 * 25) H.goalIdx = (H.goalIdx + 1) % 5;
            if (me.x == H.lastx && me.y == H.lasty) H.stuck++; else H.stuck = 0;
            H.lastx = me.x; H.lasty = me.y;
            if (H.stuck == 5) printf("[bot] OBSTACLE: no progress at (%d,%d) heading to (%d,%d)\n", me.x, me.y, gx, gy);
            if (H.stuck >= 10) H.goalIdx = (H.goalIdx + 1) % 5;
            if (planStep(me.x, me.y, gx, gy, H.stuck / 5, &tx, &ty)) bot_move_to(tx, ty);
            if (++H.steps % 25 == 0) printf("[bot] exploring, pos=(%d,%d) goal=(%d,%d) monsters=%d\n", me.x, me.y, gx, gy, n);
        }
        break;
    }
    case S_FIGHT: {
        BotMonster ms[32];
        if (!bot_self(H.gameName, H.charName, &me)) break;
        int n = bot_monsters(H.gameName, H.charName, 200, ms, 32);
        const BotMonster* t = nullptr;
        for (int i = 0; i < n; i++) if (ms[i].id == H.target) t = &ms[i];
        const bool dead = H.attacked && (!t || t->life <= 0 || t->mode == 0 || t->mode == 12);
        if (dead) {
            printf("[bot] target dead (id=%u)\n", H.target);
            printf("[bot] xp before=%u after=%u level %d -> %d\n", H.xp0, me.xp, H.level0, me.level);
            if (H.xp0 < me.xp) H.exitCode = 0; else fail("xp did not increase");
            const uint8_t l = 0x69; sendBytes(&l, 1);
            next(S_LEAVE);
            break;
        }
        {   // Send a new attack only after the previous one produced a swing (own mode 7 or 8) and that swing ended:
            // resending mid-swing restarts it and the hit frame is never reached. Fallback: resend after 100 ticks.
            const int mode = bot_self_mode(H.gameName, H.charName);
            if (mode == 7 || mode == 8) H.swung = true;
            else if (!H.attacked || H.swung || H.stepTicks - H.lastAttack > 100) {
                bot_attack_unit(H.target);
                if (!H.attacked) printf("[bot] attacking id=%u\n", H.target);
                H.attacked = true; H.swung = false; H.lastAttack = H.stepTicks;
            }
        }
        if (H.stepTicks % 50 == 0 && t) printf("[bot] fight: target life=%d mode=%d dist=(%d,%d) self life=%d\n", t->life, t->mode, t->x - me.x, t->y - me.y, me.life);
        break;
    }
    case S_LEAVE:
        if (H.left || H.stepTicks > 25 * 3) return 1;
        break;
    }
    return 0;
}

// Faster than real time: RD_FPS = engine frame rate, RD_PUMP_MS = ms of extra frame passes per server pass (both unset = real time).
// The server loop runs at most one frame per pass and sleeps between passes, so passes are repeated here. The bot steps twice per
// game frame, as in real time (about 48 passes/s for 25 frames/s), so its tick counters keep their real-time meaning.
// Pumping starts only after the character is set up (S_WALK): joining needs real-time passes. See docs/SPEED.md.
static long wallMs() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L; }
static int32_t RD_CALL onTick(void*) {
    static int fps = -1, pumpMs = 0;
    if (fps < 0) { fps = getenv("RD_FPS") ? atoi(getenv("RD_FPS")) : 0; pumpMs = getenv("RD_PUMP_MS") ? atoi(getenv("RD_PUMP_MS")) : 0; if (fps > 0) bot_set_frame_rate(fps); }
    if (pumpMs <= 0 || !H.gameName[0] || H.step < S_WALK) return botStep();
    int last = bot_game_frame(H.gameName);
    if (last < 0) return botStep();
    int32_t r = botStep();
    const long t0 = wallMs(); bool half = false;
    while (!r && wallMs() - t0 < pumpMs) {
        bot_pump_pass();
        if (H.sock >= 0) pump();
        const int f = bot_game_frame(H.gameName);
        if (f != last) { last = f; r = botStep(); half = true; }
        else if (half) { half = false; r = botStep(); }
        else usleep(200);
    }
    return r;
}

int main() {
    const char *dir = getenv("D2_MPQ_DIR"), *d2s = getenv("RD_D2S");
    if (!dir || !d2s) { fprintf(stderr, "set D2_MPQ_DIR and RD_D2S\n"); return 2; }
    if (getenv("RD_STAGE")) H.stage = getenv("RD_STAGE")[0];
    if (getenv("RD_PORT")) kPort = (uint16_t)atoi(getenv("RD_PORT"));
    FILE* f = fopen(d2s, "rb");
    if (!f) { perror(d2s); return 2; }
    uint8_t b[16384]; size_t n = fread(b, 1, sizeof b, f); fclose(f);
    H.save.assign(b, b + n);
    memcpy(H.charName, b + 0x14, 16); H.charClass = b[0x28];
    bot_set_sender(sendBytes);

    rd_server_config cfg;
    rd_server_config_init(&cfg);
    cfg.data_dir = dir; cfg.listen_port = kPort; cfg.connections_per_ip = -1; cfg.raw_stream = 1;
    rd_realm_callbacks realm = {};
    realm.validate_join = validateJoin; realm.load_character = loadCharacter; realm.save_character = saveCharacter;
    realm.on_player_enter = onEnter; realm.on_player_leave = onLeave; realm.on_tick = onTick;
    if (rd_server_create(&cfg, &realm, &H.server) != RD_OK) { fprintf(stderr, "rd_server_create failed\n"); return 2; }
    rd_server_run(H.server);
    rd_server_destroy(H.server);
    if (H.fails) H.exitCode = 1;
    printf("[bot] exit %d\n", H.exitCode);
    return H.exitCode;
}
