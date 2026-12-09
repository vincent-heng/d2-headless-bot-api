// Replay recorder: runs the example bot (simple_bot_run) with an observer that samples the game through
// the bot API once per engine frame, and writes one replay JSON (format v2, docs/REPLAY_FORMAT.md) when
// the run ends. Times are game seconds (engine frames / 25), so they do not depend on the run speed.
// Environment, besides the example bot's own: BOT_REPLAY (output file, default replay.json),
// BOT_REC_STEP (game seconds between stored frames, default 0.5), BOT_REC_STRIDE (engine frames between
// scans, default 5), BOT_REC_TITLE (appended to the title), BOT_REC_SCHEMATIC=1 (record nothing read from the
// game's data files: "Area N" and "Monster N" instead of names, and a corridor along the path instead of
// the level map; this is how the replay bank is made, see docs/REPLAY_FORMAT.md).
// Run: scripts/run_recorder.sh, which also validates the result with recorder/check_replay.py.
#include <time.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "bot_api.h"
#include "replay.h"
#include "simple_bot.h"

namespace {

const double kFps = 25.0;      // engine frames per game second
const int kMonsterRange = 18;  // monsters recorded around the player
const int kWindow = 160;       // half size of the collision window read around the player

struct Recorder {
    double step = 0.5;  // game seconds between stored frames
    int stride = 5;     // engine frames between scans
    bool schematic = false;  // no names and no map from the game files
    Replay replay;
    std::map<uint32_t, bool> seenItems;  // item ids already in the bags; a new one is a pickup
    bool itemsKnown = false;
    int lastGold = -1;  // gold at the previous scan of this game; a rise is a pile picked up
    std::map<uint32_t, bool> dead;
    std::map<int, std::string> monsterNames;
    int firstFrame = -1, lastScan = -1, lastPhase = -1, lastCollision = -1000, lastWarpRead = -1000;
    int lastLevelId = -1, lastCharLevel = 0;
    double nextStored = 0;
    bool done = false;
    int run = 0, runKills = 0;  // game number (stage R: one game per run), and kills seen in it
    bool firstScanOfGame = true;
    bool exited = false;        // the exit event of this game was written
    double offset = 0, lastT = 0;  // game time at which this game starts in the replay, and the last time stored
    double wall0 = 0, wall1 = 0, inScans = 0;
    long scans = 0;
};
Recorder R;

double wallS() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

std::string monsterName(int classId) {
    auto it = R.monsterNames.find(classId);
    if (it != R.monsterNames.end()) return it->second;
    char buf[128];
    std::string name = !R.schematic && bot_monster_name(classId, buf, sizeof buf) ? buf : "Monster " + std::to_string(classId);
    R.monsterNames[classId] = name;
    return name;
}

std::string levelName(int levelId) {
    char buf[128];
    if (R.schematic) return "Area " + std::to_string(levelId);
    return bot_level_name(levelId, buf, sizeof buf) ? buf : "Level " + std::to_string(levelId);
}

void addEvent(double t, int levelId, const char* kind, const std::string& name = "") {
    ReplayEvent e;
    e.t = t;
    e.levelId = levelId;
    e.kind = kind;
    e.name = name;
    R.replay.addEvent(e);
}

void scan(const SimpleBotFrame& f) {
    BotSelf me = {};
    if (!bot_self(f.game, f.charName, &me)) return;
    if (R.firstFrame < 0) {
        R.firstFrame = f.frame;
        R.wall0 = wallS();
    }
    const double t = R.offset + (f.frame - R.firstFrame) / kFps;
    const int elid = bot_level_id(f.game, f.charName);  // the engine's level id
    if (elid <= 0) return;
    // The replay's area key: one range of ids per game, so that two games never share a map even when their
    // seeds, and so their levels, differ (the viewer shows the map of the current game only).
    const int lid = (f.run - 1) * 1000 + elid;
    R.lastT = t;
    if (R.firstScanOfGame) {  // a game joined after the first: the time continues where the last game ended
        R.firstScanOfGame = false;
        if (f.runs > 1) addEvent(t, lid, "join", "Joined game " + std::to_string(f.run) + " of " + std::to_string(f.runs));
    }
    if (lid != R.lastLevelId) {
        R.replay.setLevelName(lid, levelName(elid));
        // The headless server changes level within one frame (no loading screen), so "leave" and "area" carry
        // the same time; they are recorded as a pair so that a viewer can show the transition.
        if (R.lastLevelId > 0) addEvent(t, R.lastLevelId, "leave", levelName(R.lastLevelId % 1000));
        addEvent(t, lid, "area", levelName(lid));
        R.lastLevelId = lid;
    }
    {  // pickups: items that were not in the bags at the previous scan (a scan is every 5 frames)
        BotItem items[64];
        const int n = bot_items(f.game, f.charName, items, 64);
        for (int i = 0; i < n; i++) {
            if (R.seenItems[items[i].id]) continue;
            R.seenItems[items[i].id] = true;
            // the first read is the starting kit, and the worn items settle in during the first seconds; later, anything
            // new is a pickup, even one that went straight to a worn slot (arrows in a quiver)
            if (!R.itemsKnown || (items[i].loc == BIL_EQUIPPED && f.frame - R.firstFrame < 75)) continue;
            ReplayEvent e;
            e.t = t;
            e.levelId = lid;
            e.kind = "loot";
            e.item = R.schematic ? "Item" : items[i].name[0] ? items[i].name : items[i].code;  // the name comes from your game files
            e.quality = items[i].quality;
            R.replay.addEvent(e);
        }
        R.itemsKnown = n >= 0;
    }
    {
        BotStats gst = {};
        if (bot_stats(f.game, f.charName, &gst)) {
            if (R.lastGold >= 0 && gst.gold > R.lastGold) {
                ReplayEvent e;
                e.t = t;
                e.levelId = lid;
                e.kind = "gold";
                e.amount = gst.gold - R.lastGold;
                R.replay.addEvent(e);
            }
            R.lastGold = gst.gold;
        }
    }
    R.replay.setArrival(lid, me.x, me.y);
    if (f.frame - R.lastCollision >= 25) {  // the map: one collision window per game second
        R.lastCollision = f.frame;
        const int w = 2 * kWindow + 1;
        std::vector<uint8_t> cells((size_t)w * w);
        if (bot_collision(f.game, f.charName, me.x - kWindow, me.y - kWindow, w, w, cells.data()))
            R.replay.addCollision(lid, me.x - kWindow, me.y - kWindow, w, w, cells.data());
    }
    if (!R.replay.hasWarps(lid) && f.frame - R.lastWarpRead >= 50) {
        R.lastWarpRead = f.frame;
        int xs[BOT_MAX_WARPS], ys[BOT_MAX_WARPS];
        const int k = bot_level_warps(f.game, f.charName, elid, xs, ys, BOT_MAX_WARPS);
        if (k >= 0) {
            std::vector<std::pair<int, int>> warps;
            for (int q = 0; q < k; q++) warps.push_back({xs[q], ys[q]});
            R.replay.setWarps(lid, warps);
        }
    }
    if (me.level != R.lastCharLevel) {
        if (R.lastCharLevel) {
            ReplayEvent e;
            e.t = t;
            e.levelId = lid;
            e.kind = "level";
            e.lvl = me.level;
            R.replay.addEvent(e);
        }
        R.lastCharLevel = me.level;
    }
    BotMonster ms[64];
    const int n = std::max(0, bot_monsters(f.game, f.charName, kMonsterRange, ms, 64));
    for (int i = 0; i < n; i++) {
        const bool isDead = ms[i].life <= 0 || ms[i].mode == 0 || ms[i].mode == 12;
        if (isDead && !R.dead[ms[i].id] && ms[i].maxlife > 0) {
            R.dead[ms[i].id] = true;
            R.runKills++;
            ReplayEvent e;
            e.t = t;
            e.levelId = lid;
            e.kind = "kill";
            e.type = monsterName(ms[i].type);
            e.x = ms[i].x;
            e.y = ms[i].y;
            R.replay.addEvent(e);
        }
    }
    if (t + 1e-9 >= R.nextStored || (f.leaving && !R.done)) {  // always store the final state (it holds the last kill's xp)
        R.nextStored = (std::floor(t / R.step) + 1) * R.step;
        BotStats st = {};
        bot_stats(f.game, f.charName, &st);
        ReplayFrame fr = {t, lid, me.x, me.y, me.life, me.maxlife, st.mana, st.maxmana, (int)me.xp, me.level, {}};
        for (int i = 0; i < n; i++)
            fr.mon.push_back({ms[i].id, monsterName(ms[i].type), ms[i].x, ms[i].y, std::max(ms[i].life, 0), ms[i].maxlife});
        R.replay.addFrame(fr);
    }
    if (f.leaving && f.run < f.runs && !R.exited) {
        addEvent(t, lid, "exit", "Left game " + std::to_string(f.run) + " of " + std::to_string(f.runs) + ", " + std::to_string(R.runKills) + " kills");
        R.exited = true;
    }
    if (!R.done && f.leaving && f.run >= f.runs) {
        addEvent(t, lid, "done", f.runs > 1 ? "All runs done, leaving the game" : "Kill target reached, leaving the game");
        R.done = true;
    }
}

// Scans every `stride` frames, and always when the bot changes task (to catch short phases).
void onFrame(void*, const SimpleBotFrame* f) {
    if (f->run != R.run) {  // a new game: frame counters, unit ids and the item baseline start over
        if (R.run > 0) {
            R.offset = R.lastT;
            R.firstFrame = -1;
            R.lastScan = R.lastPhase = -1;
            R.lastCollision = R.lastWarpRead = -1000;
            R.lastLevelId = -1;
            R.nextStored = R.offset;
            R.dead.clear();
            R.seenItems.clear();
            R.itemsKnown = false;
            R.lastGold = -1;
            R.runKills = 0;
            R.exited = false;
            R.firstScanOfGame = true;
        }
        R.run = f->run;
    }
    if (R.lastScan >= 0 && f->frame - R.lastScan < R.stride && f->phase == R.lastPhase) return;
    R.lastScan = f->frame;
    R.lastPhase = f->phase;
    const double w = wallS();
    scan(*f);
    R.wall1 = wallS();
    R.inScans += R.wall1 - w;
    R.scans++;
}

int finish() {
    const std::vector<ReplayFrame>& frames = R.replay.frames();
    if (frames.empty()) {
        fprintf(stderr, "[rec] nothing recorded\n");
        return 1;
    }
    if (!R.done) addEvent(frames.back().t, frames.back().levelId, "done", "Run ended (timeout)");
    R.replay.attributeKillXp();
    const double game = frames.back().t, wall = R.wall1 - R.wall0;
    fprintf(stderr, "[rec] %zu frames stored, %ld scans, game %.1f s, wall %.1f s, speed x%.1f, scans %.1f s (%.1f%% of wall time)\n",
            frames.size(), R.scans, game, wall, wall > 0 ? game / wall : 0.0, R.inScans, wall > 0 ? 100 * R.inScans / wall : 0.0);
    std::string title = std::string("Example bot run, seed ") + (getenv("BOT_SEED") ? getenv("BOT_SEED") : "default");
    if (const char* extra = getenv("BOT_REC_TITLE")) title += extra;
    const char* path = getenv("BOT_REPLAY") ? getenv("BOT_REPLAY") : "replay.json";
    FILE* out = fopen(path, "wb");
    if (!out) {
        perror(path);
        return 1;
    }
    const std::string json = R.replay.toJson(title, kFps, R.schematic);
    const bool ok = fwrite(json.data(), 1, json.size(), out) == json.size();
    return (fclose(out) == 0 && ok) ? 0 : 1;
}

}  // namespace

int main() {
    if (const char* s = getenv("BOT_REC_STEP")) R.step = std::max(0.04, atof(s));
    if (const char* s = getenv("BOT_REC_STRIDE")) R.stride = std::max(1, atoi(s));
    if (const char* s = getenv("BOT_REC_SCHEMATIC")) R.schematic = atoi(s) != 0;
    const SimpleBotObserver observer = {onFrame, nullptr};
    const int rc = simple_bot_run(&observer);
    const int written = finish();
    return rc ? rc : written;
}
