// Harness of the scenario bots (see scenario.h). The join, the server stream and the faster-than-real-time loop
// follow simple_bot.cpp; the client packets all go through the bot API, the join and leave packets included.
#include "scenario.h"

#include <redivivus/server.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <set>

// Packet size table of the engine's client-side stream parser (D2Net), used to split the server's stream.
namespace D2Net::Game::Server {
size_t GetIncomingPacketSizeFromTableAndVariableSize(char* pBytes, size_t nSize, int* pExpected);
}

namespace {

const uint32_t kJoinHash = 0x5eed1234u;  // any value: validateJoin only compares it with itself

enum Phase { P_CREATE, P_CONNECT, P_LOGON, P_WAIT_LOAD, P_SETTLE, P_TASKS, P_LEAVE, P_DONE };

struct Harness {
    rd_server* server = nullptr;
    uint16_t port = 4123;
    Phase phase = P_CREATE;
    int ticks = 0, phaseTicks = 0, sock = -1, sendFailures = 0;
    rd_game_id game = 0;
    std::vector<uint8_t> in, save;
    bool greeted = false, loadPending = false, entered = false, left = false;
    rd_request_id loadReq = 0;
    char charName[17] = {}, gameName[16] = "scenario";
    uint8_t charClass = 0;
    const Scenario* tasks = nullptr;
    size_t task = 0;
    std::set<int> sent;
    int exitCode = 1;
    Ctx ctx;
};
Harness H;

void sendBytes(const uint8_t* p, size_t n) {
    if (n) H.sent.insert(p[0]);
    if (H.sock < 0 || send(H.sock, p, n, 0) != (ssize_t)n) {
        perror("send");
        H.sendFailures++;
    }
}
void phase(Phase p) {
    H.phase = p;
    H.phaseTicks = 0;
}
int fail(const char* why) {
    printf("[scenario] FAIL: %s\n", why);
    H.exitCode = 1;
    return 1;
}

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
    size_t off = 0;
    while (off < H.in.size()) {
        int sz = 0;
        if (!D2Net::Game::Server::GetIncomingPacketSizeFromTableAndVariableSize((char*)H.in.data() + off, H.in.size() - off, &sz) || sz <= 0) break;
        if ((size_t)sz > H.in.size() - off) break;
        H.ctx.received[H.in[off]]++;
        H.ctx.last[H.in[off]].assign(H.in.begin() + off, H.in.begin() + off + sz);
        off += (size_t)sz;
    }
    H.in.erase(H.in.begin(), H.in.begin() + off);
}

int32_t RD_CALL validateJoin(void*, const rd_join_request* req, rd_join_grant* grant) {
    if (req->game_id != H.game || req->game_hash != kJoinHash || strcmp(req->char_name, H.charName) != 0) return 0;
    snprintf(grant->account_name, sizeof grant->account_name, "scenariobot");
    return 1;
}
void RD_CALL loadCharacter(void*, const rd_character_request* req) {
    H.loadReq = req->request_id;
    H.loadPending = true;
}
void RD_CALL saveCharacter(void*, const rd_character_save*) {}
void RD_CALL onEnter(void*, const rd_player_info*) { H.entered = true; }
void RD_CALL onLeave(void*, const rd_player_info*) { H.left = true; }

void report() {
    printf("[scenario] sent:");
    for (int op : H.sent) printf(" %02X", op);
    printf("\n[scenario] received:");
    for (int i = 0; i < 256; i++)
        if (H.ctx.received[i]) printf(" %02X x%d", i, H.ctx.received[i]);
    printf("\n");
    if (const char* log = getenv("SCENARIO_SENT_LOG")) {
        if (FILE* f = fopen(log, "a")) {
            for (int op : H.sent) fprintf(f, "%02X\n", op);
            fclose(f);
        }
    }
}

int32_t step() {
    H.ticks++;
    H.phaseTicks++;
    if (H.ticks > kTicksPerSecond * 600) return fail("timeout");
    if (H.loadPending) {
        H.loadPending = false;
        if (rd_character_deliver(H.server, H.loadReq, H.save.data(), (uint32_t)H.save.size()) != RD_OK) return fail("character delivery");
    }
    if (H.sock >= 0) pump();
    Ctx& c = H.ctx;
    switch (H.phase) {
    case P_CREATE: {
        const char* seed = getenv("BOT_SEED");
        bot_set_seed(seed ? (uint32_t)strtoul(seed, nullptr, 0) : 12345u);
        rd_game_params p = {};
        p.name = H.gameName;
        p.expansion = 1;
        if (rd_game_create(H.server, &p, &H.game) != RD_OK) return fail("game create");
        phase(P_CONNECT);
        break;
    }
    case P_CONNECT: {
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
        phase(P_LOGON);
        break;
    }
    case P_LOGON:
        if (H.phaseTicks == 5) {
            if (!bot_game_logon(kJoinHash, (uint16_t)H.game, H.charClass, H.charName)) return fail("bot_game_logon refused the character name");
            phase(P_WAIT_LOAD);
        }
        break;
    case P_WAIT_LOAD:
        if (H.phaseTicks == kTicksPerSecond) {
            bot_enter_game();
            phase(P_SETTLE);
        }
        break;
    case P_SETTLE:
        if (H.phaseTicks > kTicksPerSecond * 20) return fail("the character did not enter the game");
        if (H.entered && H.phaseTicks > kTicksPerSecond && bot_self(H.gameName, H.charName, &c.me)) {
            printf("[scenario] in game: %s at (%d,%d), level %d, life %d/%d\n", H.charName, c.me.x, c.me.y, c.me.level, c.me.life, c.me.maxlife);
            phase(P_TASKS);
        }
        break;
    case P_TASKS: {
        if (H.task >= H.tasks->size()) {
            bot_leave_game();
            phase(P_LEAVE);
            break;
        }
        const Task& t = (*H.tasks)[H.task];
        if (H.phaseTicks == 1) printf("[task] %s\n", t.name.c_str());
        bot_self(H.gameName, H.charName, &c.me);
        c.t = H.phaseTicks - 1;
        const int r = t.fn(c);
        if (r == TASK_FAIL) {
            printf("[scenario] task failed: %s\n", t.name.c_str());
            c.hardFailures++;
            bot_leave_game();
            phase(P_LEAVE);
        } else if (r == TASK_NEXT) {
            H.task++;
            phase(P_TASKS);
        }
        break;
    }
    case P_LEAVE:
        if (H.left) {
            check(c, "left the game (0x69)", true);
            report();
            H.exitCode = (c.hardFailures == 0 && H.task >= H.tasks->size() && !H.sendFailures) ? 0 : 1;
            phase(P_DONE);
            return 1;
        }
        if (H.phaseTicks > kTicksPerSecond * 10) {
            report();
            return fail("the server did not see the leave packet");
        }
        break;
    case P_DONE:
        return 1;
    }
    return 0;
}

long wallMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

// Faster than real time as in simple_bot.cpp (docs/SPEED.md); joining runs in real time.
int32_t RD_CALL onTick(void*) {
    static int fps = -1, pumpMs = 0;
    if (fps < 0) {
        fps = getenv("BOT_FPS") ? atoi(getenv("BOT_FPS")) : 0;
        pumpMs = getenv("BOT_PUMP_MS") ? atoi(getenv("BOT_PUMP_MS")) : 0;
        if (fps > 0) bot_set_frame_rate(fps);
    }
    int last = (pumpMs > 0 && H.phase >= P_TASKS && H.phase != P_DONE) ? bot_game_frame(H.gameName) : -1;
    int32_t r = step();
    if (last < 0) return r;
    const long t0 = wallMs();
    bool half = false;
    while (!r && wallMs() - t0 < pumpMs) {
        bot_pump_pass();
        if (H.sock >= 0) pump();
        const int f = bot_game_frame(H.gameName);
        if (f != last) {
            last = f;
            r = step();
            half = true;
        } else if (half) {
            half = false;
            r = step();
        } else {
            usleep(200);
        }
    }
    return r;
}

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

int scenario_main(const char* title, const Scenario& tasks) {
    const char* dir = getenv("D2_MPQ_DIR");
    const char* d2s = getenv("BOT_D2S");
    if (!dir || !d2s) {
        fprintf(stderr, "set D2_MPQ_DIR (your own Diablo II 1.14d folder) and BOT_D2S (a .d2s save)\n");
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
    printf("[scenario] %s\n", title);
    H.tasks = &tasks;
    H.ctx.game = H.gameName;
    H.ctx.name = H.charName;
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
    printf("[scenario] exit %d (%d hard failures, %d checks without effect)\n", H.exitCode, H.ctx.hardFailures, H.ctx.softMisses);
    return H.exitCode;
}

// ---- Task builders ----

Task act(const std::string& name, std::function<void(Ctx&)> f, int waitSteps) {
    return {name, [f, waitSteps](Ctx& c) {
                if (c.t == 0) f(c);
                return c.t >= waitSteps ? TASK_NEXT : TASK_RUN;
            }};
}

Task until(const std::string& name, std::function<bool(Ctx&)> pred, int timeout, bool hard) {
    return {name, [name, pred, timeout, hard](Ctx& c) {
                if (pred(c)) {
                    check(c, name, true, hard);
                    return TASK_NEXT;
                }
                if (c.t < timeout) return TASK_RUN;
                check(c, name, false, hard);
                return hard ? TASK_FAIL : TASK_NEXT;
            }};
}

Task wait(int n) {
    return {"wait", [n](Ctx& c) { return c.t >= n ? TASK_NEXT : TASK_RUN; }};
}

Task teleportNear(const std::string& name, std::function<bool(Ctx&, int*, int*)> where, int radius, int minRadius) {
    return {name, [name, where, radius, minRadius](Ctx& c) {
                int x = 0, y = 0, fx = 0, fy = 0;
                if (!where(c, &x, &y)) {
                    // Not in the rooms loaded around the player: head for the level's centre, then its corners in turn,
                    // with teleports of up to 30 cells onto loaded floor, until the target shows up.
                    if (c.t % 10 == 0) {
                        const int which = (c.t / (kTicksPerSecond * 3)) % 5;  // BOT_POINT_CENTRE, then the four corners
                        int px = 0, py = 0;
                        if (bot_level_point(c.game, c.name, bot_level_id(c.game, c.name), which == 0 ? BOT_POINT_CENTRE : which + 1, &px, &py)) {
                            const double dx = px - c.me.x, dy = py - c.me.y, len = std::sqrt(dx * dx + dy * dy);
                            for (int step = 30; len > 3 && step >= 6; step -= 6) {
                                const double k = std::min((double)step, len) / len;
                                if (freeCellNear(c, c.me.x + (int)(dx * k), c.me.y + (int)(dy * k), 4, &fx, &fy)) {
                                    bot_teleport(c.game, c.name, fx, fy);
                                    break;
                                }
                            }
                        }
                    }
                    if (c.t < kTicksPerSecond * 12) return TASK_RUN;
                    check(c, name + ": target not found", false);
                    return TASK_FAIL;
                }
                const int d = std::max(std::abs(c.me.x - x), std::abs(c.me.y - y));
                if (d <= radius + 1 && d >= minRadius - 1) return TASK_NEXT;
                if (c.t % 5 == 0 && freeCellNear(c, x, y, radius, &fx, &fy, minRadius)) bot_teleport(c.game, c.name, fx, fy);
                if (c.t > kTicksPerSecond * 15) {
                    check(c, name, false);
                    return TASK_FAIL;
                }
                return TASK_RUN;
            }};
}

// ---- Checks and reads ----

void check(Ctx& c, const std::string& name, bool ok, bool hard) {
    printf("[check] %s: %s\n", name.c_str(), ok ? "ok" : hard ? "FAILED" : "no effect (soft)");
    // The server answers NPC transactions with packet 0x2A (result code at offset 2): print the last one on a miss.
    if (!ok && !c.last[0x2A].empty()) {
        printf("[scenario]   last server 0x2A:");
        for (uint8_t b : c.last[0x2A]) printf(" %02X", b);
        printf("\n");
    }
    if (!ok && hard) c.hardFailures++;
    if (!ok && !hard) c.softMisses++;
}

bool findMonster(Ctx& c, int classId, BotMonster* out, int maxDist) {
    static BotMonster ms[256];
    const int n = bot_monsters(c.game, c.name, maxDist, ms, 256);
    for (int i = 0; i < n; i++)
        if (ms[i].type == classId) {
            *out = ms[i];
            return true;
        }
    return false;
}

bool findObject(Ctx& c, int classId, BotObject* out, int maxDist) {
    static BotObject os[256];
    const int n = bot_objects(c.game, c.name, maxDist, os, 256);
    for (int i = 0; i < n; i++)
        if (os[i].classId == classId) {
            *out = os[i];
            return true;
        }
    return false;
}

bool findGround(Ctx& c, uint32_t guid, BotGroundItem* out) {
    static BotGroundItem gs[128];
    const int n = bot_ground_items(c.game, c.name, 60, gs, 128);
    for (int i = 0; i < n; i++)
        if (gs[i].id == guid) {
            *out = gs[i];
            return true;
        }
    return false;
}

bool findItem(Ctx& c, uint32_t guid, BotItem* out) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    for (int i = 0; i < n; i++)
        if (is[i].id == guid) {
            *out = is[i];
            return true;
        }
    return false;
}

bool findItemCode(Ctx& c, const char* code, int loc, BotItem* out) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    for (int i = 0; i < n; i++)
        if (strcmp(is[i].code, code) == 0 && (loc < 0 || is[i].loc == loc)) {
            *out = is[i];
            return true;
        }
    return false;
}

bool cursorItem(Ctx& c, BotItem* out) {
    static BotItem is[128];
    const int n = bot_items(c.game, c.name, is, 128);
    for (int i = 0; i < n; i++)
        if (is[i].loc == BIL_CURSOR) {
            *out = is[i];
            return true;
        }
    return false;
}

BotStats stats(Ctx& c) {
    BotStats s = {};
    bot_stats(c.game, c.name, &s);
    return s;
}

bool freeCellNear(Ctx& c, int x, int y, int radius, int* fx, int* fy, int minRadius) {
    enum { N = 41 };
    static uint8_t cells[N * N];
    const int x0 = x - N / 2, y0 = y - N / 2;
    if (!bot_collision(c.game, c.name, x0, y0, N, N, cells)) return false;
    for (int r = std::max(1, minRadius); r <= radius && r <= N / 2; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                if (std::abs(dx) != r && std::abs(dy) != r) continue;
                const int cx = x + dx, cy = y + dy;
                if (cells[(cy - y0) * N + (cx - x0)] != 2 || (cx == c.me.x && cy == c.me.y)) continue;
                *fx = cx;
                *fy = cy;
                return true;
            }
    return false;
}
