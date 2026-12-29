#include "replay.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace {

// Length of the valid UTF-8 sequence starting at s[i], or 0 if it is not valid.
size_t utf8Length(const std::string& s, size_t i) {
    const unsigned char c = (unsigned char)s[i];
    size_t n;
    uint32_t cp;
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) { n = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
    else return 0;
    if (i + n > s.size()) return 0;
    for (size_t k = 1; k < n; k++) {
        const unsigned char b = (unsigned char)s[i + k];
        if ((b & 0xC0) != 0x80) return 0;
        cp = cp << 6 | (b & 0x3F);
    }
    const uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
    if (cp < minimum[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;  // overlong, out of range, surrogate
    return n;
}

void appendf(std::string& out, const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) out.append(buf, (size_t)std::min(n, (int)sizeof buf - 1));
}

std::string quoted(const std::string& s) { return "\"" + jsonEscape(s) + "\""; }

// One frame and one event, relative to the origin (ox, oy) of area `a`.
void writeFrame(std::string& out, const ReplayFrame& f, int a, int ox, int oy) {
    appendf(out, "{\"a\":%d,\"t\":%.2f,\"x\":%d,\"y\":%d,\"hp\":%d,\"mhp\":%d,\"mp\":%d,\"mmp\":%d,\"xp\":%d,\"lvl\":%d,\"mon\":[",
            a, f.t, f.x - ox, f.y - oy, f.hp, f.mhp, f.mp, f.mmp, f.xp, f.lvl);
    for (size_t i = 0; i < f.mon.size(); i++) {
        const ReplayMonster& m = f.mon[i];
        appendf(out, "%s[%u,", i ? "," : "", m.id);
        out += quoted(m.name);
        appendf(out, ",%d,%d,%d,%d]", m.x - ox, m.y - oy, m.hp, m.mhp);
    }
    out += "]}";
}

void writeEvent(std::string& out, const ReplayEvent& e, int a, int ox, int oy) {
    appendf(out, "{\"t\":%.2f,\"a\":%d,\"k\":", e.t, a);
    out += quoted(e.kind);
    if (e.kind == "kill") {
        out += ",\"type\":" + quoted(e.type);
        appendf(out, ",\"xp\":%d,\"x\":%.1f,\"y\":%.1f", e.xp, e.x - ox, e.y - oy);
    } else if (e.kind == "level") {
        appendf(out, ",\"lvl\":%d", e.lvl);
    } else if (e.kind == "gold") {
        appendf(out, ",\"amount\":%d", e.amount);
    } else if (e.kind == "loot") {
        out += ",\"item\":" + quoted(e.item);
        appendf(out, ",\"q\":%d", e.quality);
    } else {
        out += ",\"name\":" + quoted(e.name);
    }
    out += "}";
}

}  // namespace

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) appendf(out, "\\u%04x", c);
        else if (c < 0x80) out += (char)c;
        else {
            const size_t n = utf8Length(s, i);
            if (n) out.append(s, i, n);
            else out += "\xEF\xBF\xBD";  // U+FFFD
            i += n ? n : 1;
            continue;
        }
        i++;
    }
    return out;
}

void Replay::addCollision(int levelId, int x0, int y0, int w, int h, const uint8_t* cells) {
    Level& l = levels_[levelId];
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const uint8_t v = cells[(size_t)j * w + i];
            if (!v) continue;
            const int x = x0 + i, y = y0 + j;
            const int cx = (int)std::floor((double)x / kChunk), cy = (int)std::floor((double)y / kChunk);
            std::vector<uint8_t>& chunk = l.chunks[{cx, cy}];
            if (chunk.empty()) chunk.assign((size_t)kChunk * kChunk, 0);
            uint8_t& c = chunk[(size_t)(y - cy * kChunk) * kChunk + (x - cx * kChunk)];
            if (trackTail_ && v == 2 && c != 2) {
                std::vector<int>& f = l.fresh;
                const size_t n = f.size();
                if (n && f[n - 3] == y && f[n - 2] + f[n - 1] == x) f[n - 1]++;
                else f.insert(f.end(), {y, x, 1});
            }
            if (v > c) c = v;
        }
}

void Replay::setLevelName(int levelId, const std::string& name) { levels_[levelId].name = name; }

void Replay::setKnown(int levelId) { levels_[levelId].known = true; }

bool Replay::known(int levelId) const {
    auto it = levels_.find(levelId);
    return it != levels_.end() && it->second.known;
}

void Replay::addPlace(int levelId, int x, int y, const std::string& kind, const std::string& label) {
    levels_[levelId].places.push_back({x, y, kind, label});
}

void Replay::setArrival(int levelId, int x, int y) {
    Level& l = levels_[levelId];
    if (l.hasArrival) return;
    l.hasArrival = true;
    l.arrivalX = x;
    l.arrivalY = y;
}

bool Replay::hasWarps(int levelId) const {
    auto it = levels_.find(levelId);
    return it != levels_.end() && it->second.warpsKnown;
}

void Replay::setWarps(int levelId, const std::vector<std::pair<int, int>>& warps) {
    Level& l = levels_[levelId];
    l.warps = warps;
    l.warpsKnown = true;
}

void Replay::attributeKillXp() {
    for (size_t i = std::max<size_t>(1, attributed_); i < frames_.size(); i++) {
        const int gain = frames_[i].xp - frames_[i - 1].xp;
        if (gain <= 0 || frames_[i].lvl != frames_[i - 1].lvl) continue;
        for (size_t k = events_.size(); k-- > 0;) {
            ReplayEvent& e = events_[k];
            if (e.kind == "kill" && e.t <= frames_[i].t && e.xp == 0) {
                e.xp = gain;
                break;
            }
        }
    }
    attributed_ = frames_.size();
}

// Corridor drawn around the path of the character in a schematic replay, in cells.
static const int kCorridor = 3;

bool Replay::schematicCut(int levelId, Cut* out) const {
    int minx = 0, miny = 0, maxx = 0, maxy = 0;
    bool any = false;
    for (const ReplayFrame& f : frames_) {
        if (f.levelId != levelId) continue;
        minx = any ? std::min(minx, f.x) : f.x;
        maxx = any ? std::max(maxx, f.x) : f.x;
        miny = any ? std::min(miny, f.y) : f.y;
        maxy = any ? std::max(maxy, f.y) : f.y;
        any = true;
    }
    if (!any) return false;
    const int pad = kCorridor + 1;
    out->ox = minx - pad;
    out->oy = miny - pad;
    out->w = maxx - minx + 1 + 2 * pad;
    out->h = maxy - miny + 1 + 2 * pad;
    out->rows.assign(out->h, std::string(out->w, '1'));
    auto disc = [&](int cx, int cy) {
        for (int dy = -kCorridor; dy <= kCorridor; dy++)
            for (int dx = -kCorridor; dx <= kCorridor; dx++)
                if (dx * dx + dy * dy <= kCorridor * kCorridor) out->rows[cy + dy - out->oy][cx + dx - out->ox] = '0';
    };
    const ReplayFrame* prev = nullptr;
    for (const ReplayFrame& f : frames_) {
        if (f.levelId != levelId) {
            prev = nullptr;
            continue;
        }
        const int steps = prev ? std::max(std::abs(f.x - prev->x), std::abs(f.y - prev->y)) : 0;
        for (int s = 0; s <= steps; s++)  // every cell on the segment from the previous frame
            disc(steps ? prev->x + (f.x - prev->x) * s / steps : f.x, steps ? prev->y + (f.y - prev->y) * s / steps : f.y);
        prev = &f;
    }
    return true;
}

bool Replay::cut(const Level& l, Cut* out) const {
    int minx = 0, miny = 0, maxx = -1, maxy = -1;
    bool any = false;
    for (const auto& kv : l.chunks)
        for (int j = 0; j < kChunk; j++)
            for (int i = 0; i < kChunk; i++) {
                if (!kv.second[(size_t)j * kChunk + i]) continue;
                const int x = kv.first.first * kChunk + i, y = kv.first.second * kChunk + j;
                if (!any || x < minx) minx = x;
                if (!any || y < miny) miny = y;
                if (!any || x > maxx) maxx = x;
                if (!any || y > maxy) maxy = y;
                any = true;
            }
    if (!any) return false;
    out->ox = minx;
    out->oy = miny;
    out->w = maxx - minx + 1;
    out->h = maxy - miny + 1;
    out->rows.assign(out->h, std::string(out->w, '1'));
    for (const auto& kv : l.chunks)
        for (int j = 0; j < kChunk; j++)
            for (int i = 0; i < kChunk; i++)
                if (kv.second[(size_t)j * kChunk + i] == 2)  // free; unknown and blocked stay '1'
                    out->rows[kv.first.second * kChunk + j - miny][kv.first.first * kChunk + i - minx] = '0';
    return true;
}

std::string Replay::toJson(const std::string& title, double fps, bool schematic) const {
    // Areas in order of first appearance in the frames; each gets its index and its cut.
    std::vector<int> order;
    std::map<int, Cut> cuts;
    std::map<int, int> index;
    for (const ReplayFrame& f : frames_) {
        if (index.count(f.levelId) || cuts.count(f.levelId)) continue;
        auto it = levels_.find(f.levelId);
        Cut c;
        if (schematic ? !schematicCut(f.levelId, &c) : (it == levels_.end() || !cut(it->second, &c))) continue;
        cuts[f.levelId] = c;
        index[f.levelId] = (int)order.size();
        order.push_back(f.levelId);
    }
    auto levelName = [&](int id) {
        auto it = levels_.find(id);
        return it != levels_.end() && !it->second.name.empty() ? it->second.name : "Level " + std::to_string(id);
    };

    std::string out;
    out += "{\"v\":2,\"meta\":{\"title\":" + quoted(title);
    appendf(out, ",\"fps\":%g},\n\"areas\":[\n", fps);
    for (size_t ai = 0; ai < order.size(); ai++) {
        const int id = order[ai];
        static const Level kNoLevel;
        const Level& l = schematic ? kNoLevel : levels_.at(id);
        const Cut& c = cuts.at(id);
        appendf(out, "%s{\"id\":%d,\"g\":%d,\"area\":", ai ? ",\n" : "", id, id / 1000);  // g: the game of this area (stage R: one game per 1000 ids)
        out += quoted(levelName(id));
        if (l.known) out += ",\"known\":1";
        appendf(out, ",\"origin\":[%d,%d],\"w\":%d,\"h\":%d,\"rows\":[\n", c.ox, c.oy, c.w, c.h);
        for (int j = 0; j < c.h; j++) out += "\"" + c.rows[j] + "\"" + (j + 1 < c.h ? ",\n" : "\n");
        out += "],\"marks\":[";
        std::vector<std::pair<int, int>> placed;
        auto mark = [&](int ex, int ey, const std::string& label, const char* kind) {
            const int mx = ex - c.ox, my = ey - c.oy;
            if (mx < 0 || my < 0 || mx >= c.w || my >= c.h) return;
            for (auto& p : placed)
                if (std::abs(p.first - mx) < 5 && std::abs(p.second - my) < 5) return;  // no stacked labels
            appendf(out, "%s{\"x\":%d,\"y\":%d,\"k\":\"%s\",\"label\":", placed.empty() ? "" : ",", mx, my, kind);
            out += quoted(label) + "}";
            placed.push_back({mx, my});
        };
        for (const Level::Place& p : l.places) mark(p.x, p.y, p.label, p.kind.c_str());   // first: a place wins over an arrival at its side
        bool hasArrival = l.hasArrival;
        int arrivalX = l.arrivalX, arrivalY = l.arrivalY;
        if (schematic)  // no level data: the arrival is the first position seen in the area
            for (const ReplayFrame& f : frames_)
                if (f.levelId == id) {
                    hasArrival = true;
                    arrivalX = f.x;
                    arrivalY = f.y;
                    break;
                }
        if (hasArrival) mark(arrivalX, arrivalY, ai == 0 ? "Spawn" : "Arrival", "spawn");
        // Where the character actually left the area: the last frame before a frame in another area.
        for (size_t q = 0; q + 1 < frames_.size(); q++)
            if (frames_[q].levelId == id && frames_[q + 1].levelId != id) {
                mark(frames_[q].x, frames_[q].y, "To " + levelName(frames_[q + 1].levelId), "exit");
                break;
            }
        // Every warp of the level: not necessarily the exit the character took.
        for (size_t q = 0; q < l.warps.size(); q++) mark(l.warps[q].first, l.warps[q].second, "Warp " + std::to_string(q), "exit");
        out += "]}";
    }
    out += "],\n\"frames\":[\n";
    bool first = true;
    for (const ReplayFrame& f : frames_) {
        auto it = index.find(f.levelId);
        if (it == index.end()) continue;
        const Cut& c = cuts.at(f.levelId);
        out += first ? "" : ",\n";
        first = false;
        writeFrame(out, f, it->second, c.ox, c.oy);
    }
    out += "],\n\"events\":[\n";
    first = true;
    for (const ReplayEvent& e : events_) {
        auto it = index.find(e.levelId);
        if (it == index.end()) continue;
        const Cut& c = cuts.at(e.levelId);
        out += first ? "" : ",\n";
        first = false;
        writeEvent(out, e, it->second, c.ox, c.oy);
    }
    out += "]}\n";
    return out;
}

std::string Replay::takeTail(double fps) {
    if (tailFrames_ >= frames_.size() && tailEvents_ >= events_.size()) return "";
    attributeKillXp();
    // Where the character left an area: the last position before a frame in another one.
    for (size_t i = tailFrames_; i < frames_.size(); i++) {
        const ReplayFrame& f = frames_[i];
        if (!firstLevel_) firstLevel_ = f.levelId;
        if (lastTailLevel_ && f.levelId != lastTailLevel_ && levels_[lastTailLevel_].exits.empty()) levels_[lastTailLevel_].exits.push_back({f.levelId, {lastTailX_, lastTailY_}});
        lastTailLevel_ = f.levelId;
        lastTailX_ = f.x;
        lastTailY_ = f.y;
    }
    std::vector<int> order;
    std::map<int, int> index;
    auto use = [&](int id) { if (index.emplace(id, (int)order.size()).second) order.push_back(id); };
    for (size_t i = tailFrames_; i < frames_.size(); i++) use(frames_[i].levelId);
    for (size_t i = tailEvents_; i < events_.size(); i++) use(events_[i].levelId);
    for (const auto& kv : levels_) if (!kv.second.fresh.empty()) use(kv.first);
    auto levelName = [&](int id) {
        auto it = levels_.find(id);
        return it != levels_.end() && !it->second.name.empty() ? it->second.name : "Level " + std::to_string(id);
    };

    std::string out;
    appendf(out, "{\"v\":2,\"tail\":1,\"meta\":{\"fps\":%g},\"areas\":[", fps);
    for (size_t ai = 0; ai < order.size(); ai++) {
        Level& l = levels_[order[ai]];
        appendf(out, "%s{\"id\":%d,\"area\":", ai ? "," : "", order[ai]);
        out += quoted(levelName(order[ai])) + (l.known ? ",\"known\":1" : "") + ",\"origin\":[0,0],\"free\":[";
        for (size_t i = 0; i < l.fresh.size(); i++) appendf(out, "%s%d", i ? "," : "", l.fresh[i]);
        std::vector<int>().swap(l.fresh);
        out += "],\"marks\":[";
        bool first = true;
        auto mark = [&](int x, int y, const std::string& label, const char* kind) {
            appendf(out, "%s{\"x\":%d,\"y\":%d,\"k\":\"%s\",\"label\":", first ? "" : ",", x, y, kind);
            out += quoted(label) + "}";
            first = false;
        };
        for (const Level::Place& p : l.places) mark(p.x, p.y, p.label, p.kind.c_str());
        if (l.hasArrival) mark(l.arrivalX, l.arrivalY, order[ai] == firstLevel_ ? "Spawn" : "Arrival", "spawn");
        if (!l.exits.empty()) mark(l.exits[0].second.first, l.exits[0].second.second, "To " + levelName(l.exits[0].first), "exit");
        for (size_t q = 0; q < l.warps.size(); q++) mark(l.warps[q].first, l.warps[q].second, "Warp " + std::to_string(q), "exit");
        out += "]}";
    }
    out += "],\"frames\":[";
    for (size_t i = tailFrames_; i < frames_.size(); i++) {
        if (i > tailFrames_) out += ",";
        writeFrame(out, frames_[i], index.at(frames_[i].levelId), 0, 0);
    }
    out += "],\"events\":[";
    for (size_t i = tailEvents_; i < events_.size(); i++) {
        if (i > tailEvents_) out += ",";
        writeEvent(out, events_[i], index.at(events_[i].levelId), 0, 0);
    }
    out += "]}";
    tailFrames_ = frames_.size();
    tailEvents_ = events_.size();
    return out;
}
