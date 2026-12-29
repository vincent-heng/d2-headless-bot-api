// Replay data and its JSON writer (format v2, docs/REPLAY_FORMAT.md). No engine access: recorder.cpp
// fills a Replay through the bot API, and tests/unit_tests.cpp exercises it directly.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct ReplayMonster {
    uint32_t id;
    std::string name;
    int x, y;    // engine coordinates
    int hp, mhp; // whole points
};

struct ReplayFrame {
    double t;    // game seconds since the first frame
    int levelId;
    int x, y;    // engine coordinates
    int hp, mhp, mp, mmp, xp, lvl;
    std::vector<ReplayMonster> mon;
};

struct ReplayEvent {
    double t;
    int levelId;
    std::string kind;  // "kill", "area" (joined), "leave" (left an area), "level", "loot", "gold", "exit" (left a game), "join" (joined a game) or "done"
    std::string name;  // area, leave, exit, join and done: text shown in the viewer
    std::string type;  // kill: monster name
    std::string item;  // loot: what was picked up
    int amount = 0;    // gold: gold gained
    int quality = 0;   // loot: item quality (bot_api.h BotItem.quality), 0 if unknown
    int xp = 0;        // kill: experience gained, filled by attributeKillXp
    int lvl = 0;       // level: the new character level
    double x = 0, y = 0;  // kill: engine coordinates
};

// Escapes a string for a JSON string literal. Bytes that are not valid UTF-8 are replaced with U+FFFD.
std::string jsonEscape(const std::string& s);

class Replay {
public:
    // Merges a collision window (bot_collision values: 0 unknown, 1 blocked, 2 free) into the map of a
    // level. Free wins over blocked, which wins over unknown, so every window read adds information.
    void addCollision(int levelId, int x0, int y0, int w, int h, const uint8_t* cells);
    void setLevelName(int levelId, const std::string& name);
    // The first position seen in a level (later calls are ignored).
    void setArrival(int levelId, int x, int y);
    bool hasWarps(int levelId) const;
    void setWarps(int levelId, const std::vector<std::pair<int, int>>& warps);
    // The whole layout of this level is known from the start (a town on the automap): a viewer draws it at once instead of
    // uncovering it around the character. Feed the cells with addCollision.
    void setKnown(int levelId);
    bool known(int levelId) const;
    // A fixed place of the level (a townsperson, a chest): a mark with this kind and label.
    void addPlace(int levelId, int x, int y, const std::string& kind, const std::string& label);
    void addFrame(const ReplayFrame& f) { frames_.push_back(f); }
    void addEvent(const ReplayEvent& e) { events_.push_back(e); }

    const std::vector<ReplayFrame>& frames() const { return frames_; }
    const std::vector<ReplayEvent>& events() const { return events_; }
    // Streaming: drops the frames and events written so far and keeps the maps, so the next toJson is a
    // self-contained segment that continues the timeline (frame times are not rebased).
    void resetTimeline() { frames_.clear(); events_.clear(); attributed_ = tailFrames_ = tailEvents_ = 0; }
    // A new game: drops the maps too.
    void clear() { levels_.clear(); resetTimeline(); firstLevel_ = lastTailLevel_ = 0; }

    // The xp of a kill shows up in a later frame than the kill. Each xp gain between two frames (at the
    // same character level) goes to the latest earlier kill that has no xp yet.
    // Safe to call again as frames come in: every gain is given out once.
    void attributeKillXp();

    // Live tail: small parts of the replay while it is being recorded (docs/REPLAY_FORMAT.md, "Live tail").
    // trackTail(true) makes addCollision remember the cells that become walkable. takeTail returns what was
    // added since the last call (frames, events, new walkable cells), or "" when there is nothing new. Call
    // it before resetTimeline, which drops what was not taken.
    void trackTail(bool on) { trackTail_ = on; }
    std::string takeTail(double fps);

    // The JSON document. Levels without any known cell, and frames and events in them, are left out.
    // schematic = true writes no map and no warp: the rows of an area are only a corridor (radius
    // kCorridor cells) around the positions the character stood on, so the file holds nothing read from the
    // game's level data. Level names and monster names are the caller's business.
    std::string toJson(const std::string& title, double fps, bool schematic = false) const;

private:
    // Collision cells of a level, stored in square chunks so that any coordinate fits.
    static const int kChunk = 64;
    struct Level {
        std::string name;
        std::map<std::pair<int, int>, std::vector<uint8_t>> chunks;
        std::vector<std::pair<int, int>> warps;
        struct Place { int x, y; std::string kind, label; };
        std::vector<Place> places;
        bool known = false;
        bool warpsKnown = false;
        bool hasArrival = false;
        int arrivalX = 0, arrivalY = 0;
        std::vector<int> fresh;  // live tail: runs of cells that became walkable (y, x, length), engine coordinates
        std::vector<std::pair<int, std::pair<int, int>>> exits;  // live tail: level reached, last position before it
    };
    struct Cut {  // bounding box of the known cells of a level and its rows ('0' free, '1' otherwise)
        int ox = 0, oy = 0, w = 0, h = 0;
        std::vector<std::string> rows;
    };
    bool cut(const Level& l, Cut* out) const;
    bool schematicCut(int levelId, Cut* out) const;  // rows from the frames of a level only

    std::map<int, Level> levels_;
    std::vector<ReplayFrame> frames_;
    std::vector<ReplayEvent> events_;
    size_t attributed_ = 0;                 // frames whose xp gain was given out
    bool trackTail_ = false;
    size_t tailFrames_ = 0, tailEvents_ = 0;  // frames and events already taken by takeTail
    int firstLevel_ = 0, lastTailLevel_ = 0;
    int lastTailX_ = 0, lastTailY_ = 0;
};
