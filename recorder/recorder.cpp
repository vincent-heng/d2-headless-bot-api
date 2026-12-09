// Replay recorder around the example bot (examples/simple_bot.cpp is included unchanged and its main is renamed).
// It wraps the server tick callback, samples through bot_api once per game frame stride, and writes one replay JSON (REPLAY FORMAT v2,
// see docs/REPLAY_FORMAT.md) when the run ends. Times are game seconds (engine frames / 25), independent of the run speed.
// Build: scripts/build.sh (target recorder). Run: scripts/run_recorder.sh, then `python3 recorder/recorder.py check replay.json`.
#include <redivivus/server.h>
#include <time.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

static rd_realm_callbacks g_realm;
static int32_t (RD_CALL* g_origTick)(void*) = nullptr;
static int32_t RD_CALL recTick(void* u);
static rd_result recCreate(const rd_server_config* c, const rd_realm_callbacks* r, rd_server** s) {
    g_realm = *r;
    g_origTick = r->on_tick;
    g_realm.on_tick = recTick;
    return rd_server_create(c, &g_realm, s);
}
#define rd_server_create recCreate
// Per game frame sampling: the example bot calls bot_game_frame after every frame it runs (also in its faster-than-real-time
// loop), so the call is redirected to a wrapper that samples on frame changes. The real function is reached through an asm label.
extern "C" int real_game_frame(const char*) asm("bot_game_frame");
static void recOnFrame(int frame);
extern "C" int recGameFrame(const char* g) { const int f = real_game_frame(g); recOnFrame(f); return f; }
#define bot_game_frame recGameFrame
#define main simple_bot_main
// Areas are recorded as they are visited; the run ends when the bot leaves the game.
#include "simple_bot.cpp"
#define REC_DONE (H.step == S_LEAVE)
#define REC_DONE_NAME "Kill target reached, leaving the game"
#undef main
#undef rd_server_create
#undef bot_game_frame

namespace {
const double kFps = 25.0;           // engine frames per game second (time t = frames / 25, independent of wall-clock speed)
double kStep = 0.5;                 // a frame is stored every kStep game seconds (env RD_REC_STEP)
int kStride = 5;                    // monsters, level and events are scanned every kStride game frames (env RD_REC_STRIDE)
const int kMonRange = 18, kWin = 160;  // monster radius, collision window half size around the player

struct Mon { uint32_t id; int type, x, y, hp, mhp; };
struct Frame { double t; int lvlId, x, y, hp, mhp, mp, mmp, xp, lvl; std::vector<Mon> mon; };
struct Event { double t; int lvlId; std::string k; std::string type, name; int xp = 0, lvl = 0; double x = 0, y = 0; };

std::vector<Frame> g_frames;
std::vector<Event> g_events;
std::map<uint32_t, bool> g_dead;
std::map<int, std::string> g_monName, g_lvlName;
double g_next = 0;
int g_lastLvlId = -1, g_lastLvl = 0;
bool g_doneEv = false;
int g_f0 = -1, g_lastFrame = -1, g_lastAcc = -1000, g_lastWarp = -1000, g_lastSt = -1;
bool g_lastFin = false;
// timing: wall clock of the first and last scan, scans done, time spent in sample()
double g_wall0 = 0, g_wall1 = 0, g_inSample = 0; long g_samples = 0;
double wallS() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }

void loadNames() {
    const char* p = getenv("RD_NAMES");
    FILE* f = fopen(p ? p : "replay_names.tsv", "r");
    if (!f) { fprintf(stderr, "[rec] names file missing: run recorder.py names\n"); exit(2); }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char kind; int id; char name[200];
        if (sscanf(line, "%c\t%d\t%199[^\n]", &kind, &id, name) == 3) (kind == 'm' ? g_monName : g_lvlName)[id] = name;
    }
    fclose(f);
}
std::string nm(std::map<int, std::string>& m, int id) { auto i = m.find(id); return i == m.end() ? "unknown" : i->second; }

// One accumulated collision grid per level id. The collision grid only covers rooms the server has loaded near the
// player, so every window read is merged (free 2 wins over blocked 1 over unknown 0). Each level has its own base in
// absolute engine coordinates; the map of a level is cut from its grid when the run ends.
const int kDim = 3000;
struct Lvl {
    int bx = 0, by = 0;
    std::vector<uint8_t> acc;
    std::vector<std::pair<int,int>> warps;  // every warp of the level (bot_level_warps), engine coordinates
    bool warpsRead = false;
    int spawnX = 0, spawnY = 0;     // first position seen in the level
    bool hasSpawn = false;
    // filled at the end
    int ox = 0, oy = 0, w = 0, h = 0, idx = -1;
    std::vector<std::string> rows;
};
std::map<int, Lvl> g_lvl;
void accumulate(int lid, int x, int y) {
    const int w = 2 * kWin + 1, h = w, x0 = x - kWin, y0 = y - kWin;
    std::vector<uint8_t> g((size_t)w * h);
    if (bot_collision(H.gameName, H.charName, x0, y0, w, h, g.data()) < 0) return;
    Lvl& L = g_lvl[lid];
    if (L.acc.empty()) { L.acc.assign((size_t)kDim * kDim, 0); L.bx = x - kDim / 2; L.by = y - kDim / 2; }
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        const int ax = x0 + i - L.bx, ay = y0 + j - L.by;
        if (ax < 0 || ay < 0 || ax >= kDim || ay >= kDim) continue;
        uint8_t& c = L.acc[(size_t)ay * kDim + ax];
        const uint8_t v = g[(size_t)j * w + i];
        if (v > c) c = v;
    }
}
bool cutMap(Lvl& L) {
    if (L.acc.empty()) return false;
    int minx = kDim, miny = kDim, maxx = -1, maxy = -1;
    for (int j = 0; j < kDim; j++) for (int i = 0; i < kDim; i++) if (L.acc[(size_t)j * kDim + i]) {
        minx = std::min(minx, i); maxx = std::max(maxx, i); miny = std::min(miny, j); maxy = std::max(maxy, j);
    }
    if (maxx < 0) return false;
    L.ox = L.bx + minx; L.oy = L.by + miny; L.w = maxx - minx + 1; L.h = maxy - miny + 1;
    L.rows.assign(L.h, std::string(L.w, '1'));
    for (int j = 0; j < L.h; j++) for (int i = 0; i < L.w; i++)
        if (L.acc[(size_t)(miny + j) * kDim + minx + i] == 2) L.rows[j][i] = '0';  // 2 = free, 0 unknown and 1 blocked stay '1'
    return true;
}

void addEvent(double t, int lvlId, const char* k) { Event e; e.t = t; e.lvlId = lvlId; e.k = k; g_events.push_back(e); }

void sample(int frame) {
    BotSelf me = {};
    if (!H.gameName[0] || !bot_self(H.gameName, H.charName, &me)) return;
    if (g_f0 < 0) { g_f0 = frame; g_wall0 = wallS(); }
    const double t = (frame - g_f0) / kFps;
    const int lid = bot_level_id(H.gameName, H.charName);
    if (lid <= 0) return;
    if (lid != g_lastLvlId) { addEvent(t, lid, "area"); g_events.back().name = nm(g_lvlName, lid); g_lastLvlId = lid; }
    Lvl& L = g_lvl[lid];
    if (!L.hasSpawn) { L.hasSpawn = true; L.spawnX = me.x; L.spawnY = me.y; }
    if (frame - g_lastAcc >= 25) { g_lastAcc = frame; accumulate(lid, me.x, me.y); }
    if (!L.warpsRead && frame - g_lastWarp >= 50) { g_lastWarp = frame; int xs[16], ys[16]; int k = bot_level_warps(H.gameName, H.charName, lid, xs, ys, 16); if (k >= 0) { L.warpsRead = true; fprintf(stderr, "[rec] level %d warps=%d\n", lid, k); for (int q = 0; q < k && q < 16; q++) L.warps.push_back({xs[q], ys[q]}); } }
    if (me.level != g_lastLvl) { if (g_lastLvl) { addEvent(t, lid, "level"); g_events.back().lvl = me.level; } g_lastLvl = me.level; }
    BotMonster ms[64];
    int n = bot_monsters(H.gameName, H.charName, kMonRange, ms, 64);
    if (n < 0) n = 0;
    for (int i = 0; i < n; i++) {
        const int mx = ms[i].maxlife;
        const bool dead = ms[i].life <= 0 || ms[i].mode == 0 || ms[i].mode == 12;
        if (dead && !g_dead[ms[i].id] && mx > 0) {
            g_dead[ms[i].id] = true;
            addEvent(t, lid, "kill");
            Event& e = g_events.back(); e.type = nm(g_monName, ms[i].type); e.x = ms[i].x; e.y = ms[i].y;
        }
    }
    if (t + 1e-9 >= g_next) {
        g_next = (std::floor(t / kStep) + 1) * kStep;
        BotStats st = {};
        if (!bot_stats(H.gameName, H.charName, &st)) st = {};
        Frame f = {t, lid, me.x, me.y, me.life, me.maxlife, st.mana, st.maxmana, (int)me.xp, me.level, {}};
        for (int i = 0; i < n; i++) f.mon.push_back({ms[i].id, ms[i].type, ms[i].x, ms[i].y, std::max(ms[i].life, 0), ms[i].maxlife});
        g_frames.push_back(f);
    }
    if (!g_doneEv && REC_DONE) {
        addEvent(t, lid, "done"); g_events.back().name = REC_DONE_NAME;
        g_doneEv = true;
    }
}

void onFrame(int f) {
    if (f < 0 || f == g_lastFrame) return;
    const bool chg = (int)H.step != g_lastSt;  // always sample a state change (catches the final town entry)
    if (g_lastFrame >= 0 && f - g_lastFrame < kStride && !chg) return;
    g_lastFrame = f; g_lastSt = (int)H.step;
    const double w = wallS();
    sample(f);
    g_wall1 = wallS(); g_inSample += g_wall1 - w; g_samples++;
}

void finish() {
    if (g_frames.empty()) { fprintf(stderr, "[rec] nothing recorded\n"); return; }
    const char* path = getenv("RD_REPLAY");
    FILE* f = fopen(path ? path : "replay.json", "w");
    if (!f) { perror("replay"); return; }
    if (!g_doneEv) { addEvent(g_frames.back().t, g_frames.back().lvlId, "done"); g_events.back().name = "Run ended (timeout)"; }
    // Kill xp: the xp gain shows up in a later frame than the kill, so each gain goes to the latest earlier kill without xp.
    for (size_t i = 1; i < g_frames.size(); i++) {
        const int d = g_frames[i].xp - g_frames[i - 1].xp;
        if (d <= 0 || g_frames[i].lvl != g_frames[i - 1].lvl) continue;
        for (size_t k = g_events.size(); k-- > 0;)
            if (g_events[k].k == "kill" && g_events[k].t <= g_frames[i].t && g_events[k].xp == 0) { g_events[k].xp = d; break; }
    }
    // Areas in order of first appearance in the frames.
    std::vector<int> order;
    for (auto& fr : g_frames) if (std::find(order.begin(), order.end(), fr.lvlId) == order.end() && cutMap(g_lvl[fr.lvlId])) order.push_back(fr.lvlId);
    for (size_t i = 0; i < order.size(); i++) g_lvl[order[i]].idx = (int)i;
    {
        const double gs = g_frames.back().t, ws = g_wall1 - g_wall0;
        fprintf(stderr, "[rec] timing: %zu frames stored, %ld scans, game %.1f s (%.0f engine frames), wall %.1f s, speed x%.1f, %.2f ms wall per engine frame, scans %.1f s (%.1f%%)\n",
                g_frames.size(), g_samples, gs, gs * kFps, ws, ws > 0 ? gs / ws : 0.0, gs * kFps > 0 ? 1000.0 * ws / (gs * kFps) : 0.0, g_inSample, ws > 0 ? 100 * g_inSample / ws : 0.0);
    }
    fprintf(f, "{\"v\":2,\"meta\":{\"title\":\"Example bot kill run, seed %s%s\",\"fps\":%.0f},\n\"areas\":[\n",
            getenv("RD_SEED") ? getenv("RD_SEED") : "default", getenv("RD_REC_TITLE") ? getenv("RD_REC_TITLE") : "", kFps);
    for (size_t ai = 0; ai < order.size(); ai++) {
        Lvl& L = g_lvl[order[ai]];
        fprintf(f, "%s{\"id\":%d,\"area\":\"%s\",\"origin\":[%d,%d],\"w\":%d,\"h\":%d,\"rows\":[\n", ai ? ",\n" : "", order[ai],
                nm(g_lvlName, order[ai]).c_str(), L.ox, L.oy, L.w, L.h);
        for (int j = 0; j < L.h; j++) fprintf(f, "\"%s\"%s\n", L.rows[j].c_str(), j + 1 < L.h ? "," : "");
        fprintf(f, "],\"marks\":[");
        bool m1 = true;
        std::vector<std::pair<int, int>> placed;
        auto mark = [&](int ex, int ey, const char* label, const char* kind) {
            const int mx = ex - L.ox, my = ey - L.oy;
            if (mx < 0 || my < 0 || mx >= L.w || my >= L.h) return;
            for (auto& pm : placed) if (std::abs(pm.first - mx) < 5 && std::abs(pm.second - my) < 5) return;  // no stacked labels
            placed.push_back({mx, my});
            fprintf(f, "%s{\"x\":%d,\"y\":%d,\"k\":\"%s\",\"label\":\"%s\"}", m1 ? "" : ",", mx, my, kind, label);
            m1 = false;
        };
        if (L.hasSpawn) mark(L.spawnX, L.spawnY, ai == 0 ? "Spawn" : "Arrival", "spawn");
        // Where the character actually left the area (last frame before the next area): this is the real exit used.
        for (size_t q = 0; q + 1 < g_frames.size(); q++)
            if (g_frames[q].lvlId == order[ai] && g_frames[q + 1].lvlId != order[ai]) {
                mark(g_frames[q].x, g_frames[q].y, ("To " + nm(g_lvlName, g_frames[q + 1].lvlId)).c_str(), "exit");
                break;
            }
        // Every warp of the level from bot_level_warps: not necessarily the exit the bot took.
        for (size_t q = 0; q < L.warps.size(); q++) mark(L.warps[q].first, L.warps[q].second, ("Warp " + std::to_string(q)).c_str(), "exit");
        fprintf(f, "]}");
    }
    fprintf(f, "],\n\"frames\":[\n");
    bool first = true;
    for (auto& fr : g_frames) {
        Lvl& L = g_lvl[fr.lvlId];
        if (L.idx < 0) continue;
        fprintf(f, "%s{\"a\":%d,\"t\":%.2f,\"x\":%d,\"y\":%d,\"hp\":%d,\"mhp\":%d,\"mp\":%d,\"mmp\":%d,\"xp\":%d,\"lvl\":%d,\"mon\":[", first ? "" : ",\n",
                L.idx, fr.t, fr.x - L.ox, fr.y - L.oy, fr.hp, fr.mhp, fr.mp, fr.mmp, fr.xp, fr.lvl);
        first = false;
        for (size_t i = 0; i < fr.mon.size(); i++)
            fprintf(f, "%s[%u,\"%s\",%d,%d,%d,%d]", i ? "," : "", fr.mon[i].id, nm(g_monName, fr.mon[i].type).c_str(),
                    fr.mon[i].x - L.ox, fr.mon[i].y - L.oy, fr.mon[i].hp, fr.mon[i].mhp);
        fprintf(f, "]}");
    }
    fprintf(f, "],\n\"events\":[\n");
    first = true;
    for (auto& e : g_events) {
        Lvl& L = g_lvl[e.lvlId];
        if (L.idx < 0) continue;
        fprintf(f, "%s{\"t\":%.2f,\"a\":%d,\"k\":\"%s\"", first ? "" : ",\n", e.t, L.idx, e.k.c_str());
        first = false;
        if (e.k == "kill") fprintf(f, ",\"type\":\"%s\",\"xp\":%d,\"x\":%.1f,\"y\":%.1f", e.type.c_str(), e.xp, e.x - L.ox, e.y - L.oy);
        else if (e.k == "level") fprintf(f, ",\"lvl\":%d", e.lvl);
        else fprintf(f, ",\"name\":\"%s\"", e.name.c_str());
        fprintf(f, "}");
    }
    fprintf(f, "]}\n");
    fclose(f);
}
}  // namespace

static int32_t RD_CALL recTick(void* u) {
    int32_t r = g_origTick ? g_origTick(u) : 0;
    if (H.gameName[0]) recOnFrame(real_game_frame(H.gameName));
    return r;
}

static void recOnFrame(int frame) { onFrame(frame); }

int main() {
    if (getenv("RD_REC_STEP")) kStep = atof(getenv("RD_REC_STEP"));
    if (getenv("RD_REC_STRIDE")) kStride = std::max(1, atoi(getenv("RD_REC_STRIDE")));
    loadNames();
    int rc = simple_bot_main();
    finish();
    return rc;
}
