// Moving around: the map of each level, walking on it, exploring it, and travelling between levels.
//
// The map of a level is a Grid. bot_level_map fills it at once with the layout of the whole level, as a player with a
// revealed map sees it; without that read (BOT_MAP=0, or if it fails) the grid starts empty and fills up from bot_collision
// as the character walks. The rest of this file does not care which of the two happened: it walks to what is known and
// explores what is not.
#include <algorithm>
#include <cstdlib>

#include "bot.h"

namespace {
const int kStride = 14;  // cells per move order
const int kTeleportStride = 25;
const int kTeleportSkill = 54;
const int kSight = 30;        // what counts as looked at when exploring
const int kMaxObjects = 256;  // Tristram alone lists more than 48
const int kFightOnTheWay = 14;
bool isDoor(int classId) { return classId == kObjHarrogathGate || bot_object_is_door(classId); }
}  // namespace

bool Bot::levelRect(int levelId, int* x, int* y, int* w, int* h) {
    if (bot_level_rect(game, name, levelId, x, y, w, h)) return true;
    int x1 = 0, y1 = 0;  // the corners of bot_level_point are inset by 8 tiles of 5 cells
    if (!bot_level_point(game, name, levelId, BOT_POINT_CORNER_MIN_X_MIN_Y, x, y)) return false;
    if (!bot_level_point(game, name, levelId, BOT_POINT_CORNER_MAX_X_MAX_Y, &x1, &y1)) return false;
    *x -= 40, *y -= 40;
    *w = x1 + 40 - *x, *h = y1 + 40 - *y;
    return true;
}

Bot::LevelMap& Bot::map(int levelId) {
    const auto known = maps_.find(levelId);
    if (known != maps_.end()) return known->second;
    LevelMap m;
    int x = 0, y = 0, w = 0, h = 0;
    if (!levelRect(levelId, &x, &y, &w, &h))
        throw Failed{"no rectangle for level " + std::to_string(levelId) + " (" + bot_status_name(bot_last_error()) + ")"};
    m.grid = Grid(x, y, w, h);
    const char* wanted = getenv("BOT_MAP");
    if (!wanted || atoi(wanted) != 0) {
        std::vector<uint8_t> cells((size_t)w * h);
        m.whole = bot_level_map(game, name, levelId, x, y, w, h, cells.data()) == 1;
        if (m.whole) {
            m.grid.merge(x, y, w, h, cells.data());
            m.presets.resize(1024);
            m.presets.resize((size_t)std::max(0, bot_level_presets(game, name, levelId, m.presets.data(), 1024)));
        }
    }
    m.seen = SeenMap(m.grid);
    openDoorways(m.grid);
    say("map", "level %d: %d x %d cells at (%d,%d), %s, %zu fixed units", levelId, w, h, x, y,
        m.whole ? "whole layout read" : "to be discovered on foot", m.presets.size());
    return maps_[levelId] = m;
}

void Bot::see() {
    if (frame - seenAt_ < 5) return;
    seenAt_ = frame;
    LevelMap& m = map(level);
    enum { N = 100 };
    static uint8_t cells[N * N];
    if (bot_collision(game, name, me.x - N / 2, me.y - N / 2, N, N, cells)) {
        m.grid.merge(me.x - N / 2, me.y - N / 2, N, N, cells);
        for (auto& other : maps_)  // the edge of the next level shows up before the character is in it
            if (!other.second.whole && other.first != level) other.second.grid.merge(me.x - N / 2, me.y - N / 2, N, N, cells);
    }
    m.seen.look(pos(), kSight);
    for (auto& known : maps_) openDoorways(known.second.grid);
}

// A closed door is a wall on the map. It counts as free: the way leads up to it, and unstick() opens it.
void Bot::openDoorways(Grid& grid) {
    static BotObject o[kMaxObjects];
    const int n = bot_objects(game, name, 60, o, kMaxObjects);
    for (int i = 0; i < n; i++)
        if (o[i].mode == 0 && isDoor(o[i].classId))
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) grid.set({o[i].x + dx, o[i].y + dy}, 2);
}

bool Bot::presetSpot(int type, int classId, Cell* out) {
    for (const BotPreset& p : map(level).presets)
        if (p.type == type && p.classId == classId) {
            *out = {p.x, p.y};
            return true;
        }
    return false;
}

// ---- Walking ----------------------------------------------------------------------------------------------------------

void Bot::stride(const Grid& grid, const std::vector<Cell>& path) {
    const auto& levels = skillLevels();
    const auto teleport = levels.find(kTeleportSkill);
    if (build_.teleport && !inTown() && teleport != levels.end() && teleport->second > 0 && path.size() > 8 &&
        stats.mana * 2 > stats.maxmana) {
        const Cell to = path[std::min(path.size(), (size_t)kTeleportStride) - 1];
        useRight(kTeleportSkill);
        bot_right_skill_at(to.x, to.y);
        wait(12);
        return;
    }
    const Cell to = nextStride(grid, pos(), path, kStride);
    bot_move_to(to.x, to.y);
    wait(4);
}

// Standing still although a way is known: something the map does not show is in the way.
void Bot::unstick(int stuckFrames) {
    static BotObject o[kMaxObjects];
    const int n = bot_objects(game, name, 8, o, kMaxObjects);
    for (int i = 0; i < n; i++)
        if (o[i].mode == 0 && isDoor(o[i].classId)) {
            say("walk", "opening the door at (%d,%d)", o[i].x, o[i].y);
            bot_interact(BOT_UNIT_OBJECT, o[i].id);
            wait(kSecond);
            return;
        }
    // The barricades of Act 5 are monsters that never fight.
    static BotMonster m[64];
    const int k = bot_monsters(game, name, 7, m, 64);
    for (int i = 0; i < k; i++)
        if (m[i].life > 0 &&
            (m[i].type == kBarricade1 || m[i].type == kBarricade2 || m[i].type == kBarricade3 || m[i].type == kBarricadeTower || m[i].type == kBarricade4)) {
            if (++barricadeBlows_[m[i].id] > 12) continue;  // out of reach, or it does not break
            if (barricadeBlows_[m[i].id] == 12) say("walk", "the barricade (class %d) at (%d,%d) holds, life %d", m[i].type, m[i].x, m[i].y, m[i].life);
            useLeft(0);
            bot_attack_unit(m[i].id);
            wait(kSecond);
            return;
        }
    // Monsters given up on earlier can be what stands in the way: they are close now, so they are worth another try.
    bool blocked = false;
    for (int i = 0; i < k; i++)
        if (m[i].life > 0 && givenUp_.count(m[i].id) && distance(pos(), {m[i].x, m[i].y}) < 5 && isHostile(m[i])) blocked = true, givenUp_.erase(m[i].id);
    if (blocked) return tick();
    if (stuckFrames < 3 * kSecond) return;
    say("walk", "stuck at (%d,%d): a step aside", me.x, me.y);
    bot_move_to(me.x + rand() % 17 - 8, me.y + rand() % 17 - 8);
    wait(kSecond / 2);
}

bool Bot::follow(Grid& grid, const std::function<bool(Cell)>& goal, const std::function<bool()>& arrived, int flags,
                 const std::set<int>& alsoIn) {
    std::vector<Cell> path;
    int plannedAt = -1000, movedAt = frame, noWay = 0;
    Cell last = pos();
    const int startedIn = level;
    const long long home = frame;
    Cell stuckAt = pos();
    int stuckTimes = 0, detours = 0;
    grid.forgive();
    while (!arrived()) {
        if ((level != startedIn && !alsoIn.count(level)) || frame - home > 600 * kSecond) return false;
        if (!inTown()) {
            if ((flags & FIGHT) && hostileWithin(kFightOnTheWay)) {
                clear(kFightOnTheWay + 4);
                loot(20);
                plannedAt = -1000, movedAt = frame;
                continue;
            }
            if (needsTown()) {
                townTrip("supplies");
                plannedAt = -1000, movedAt = frame;
                continue;
            }
        }
        const int still = frame - movedAt;
        if (frame - plannedAt > 2 * kSecond || path.empty()) {
            grid.merge(map(level).grid);  // what was seen since; the same grid most of the time
            path = grid.path(pos(), goal, false);
            if (path.empty() || still > 4 * kSecond) path = grid.path(pos(), goal, true);
            plannedAt = frame;
            if (path.empty()) {
                if (++noWay >= 3) return false;
                unstick(4 * kSecond);
                continue;
            }
            noWay = 0;
        }
        // Forget the part of the path already walked.
        size_t at = 0;
        for (size_t i = 0; i < path.size() && i < 60; i++)
            if (distance(pos(), path[i]) <= distance(pos(), path[at])) at = i;
        path.erase(path.begin(), path.begin() + at);
        stride(grid, path);
        if (path.size() <= 1) plannedAt = -1000;
        if (distance(pos(), last) >= 2)
            last = pos(), movedAt = frame;
        else if (still > 20 * kSecond)
            return false;
        else if (still > kSecond) {
            unstick(still);
            // Again and again at the same place: another way round, if there is one.
            if (distance(pos(), stuckAt) > 12) stuckAt = pos(), stuckTimes = 0, grid.forgive();
            if (++stuckTimes > 30) break;
            if (stuckTimes % 4 == 0 && path.size() > 3) {
                const Cell ahead = path[std::min(path.size() - 1, (size_t)(3 + stuckTimes / 8))];
                std::string units;  // what stands around: object classes, monster classes
                static BotObject o[32];
                static BotMonster m[32];
                for (int i = 0, n = bot_objects(game, name, 7, o, 32); i < n; i++) units += " o" + std::to_string(o[i].classId);
                for (int i = 0, n = bot_monsters(game, name, 7, m, 32); i < n; i++) units += " m" + std::to_string(m[i].type);
                say("walk", "the way from (%d,%d) through (%d,%d) is blocked%s%s", me.x, me.y, ahead.x, ahead.y, units.empty() ? "" : ", near", units.c_str());
                grid.avoid(ahead);
                if (++detours > 12) break;  // from one dead end to the next and back
                plannedAt = -1000;
            }
        }
    }
    grid.forgive();
    return arrived();
}

bool Bot::walkTo(Cell goal, int within, int flags) {
    const auto there = [&] { return distance(pos(), goal) <= within; };
    if (there()) return true;
    LevelMap& m = map(level);
    const auto near = [&](Cell c) { return distance(c, goal) <= within; };
    if (follow(m.grid, near, there, flags)) return true;
    if (m.whole) {
        // The layout read shows no way, the rooms as they are loaded may: go as near as it gets and look again.
        const std::vector<Cell> closest = m.grid.pathTowards(pos(), goal);
        if (closest.empty()) return false;
        const Cell end = closest.back();
        say("walk", "no way from (%d,%d) to (%d,%d), as near as (%d,%d)", me.x, me.y, goal.x, goal.y, end.x, end.y);
        const int in = level;
        follow(m.grid, [&](Cell c) { return c == end; }, [&] { return distance(pos(), end) <= 2; }, flags);
        return level == in && (there() || follow(m.grid, near, there, flags));
    }
    // The way may go through parts not seen yet: explore until one shows up.
    int lookedAt = frame;
    const int here = level;
    const bool way = explore(
        [&] {
            if (there() || level != here) return true;
            if (frame - lookedAt < 2 * kSecond) return false;
            lookedAt = frame;
            return !m.grid.path(pos(), near, true).empty();
        },
        flags);
    return way && level == here && (there() || follow(m.grid, near, there, flags));
}

bool Bot::explore(const std::function<bool()>& found, int flags) {
    const int here = level;
    LevelMap& m = map(here);
    for (int guard = 0; guard < 2000; guard++) {
        if (found()) return true;
        if (level != here) return false;
        const auto unseen = [&](Cell c) { return !m.seen.seen(c); };
        std::vector<Cell> path = m.grid.path(pos(), unseen, false);
        if (path.empty()) path = m.grid.path(pos(), unseen, true);
        if (path.empty()) return found();
        const Cell target = path.back();
        follow(m.grid, [&](Cell c) { return c == target; }, [&] { return found() || m.seen.seen(target); }, flags);
        if (level == here) m.seen.look(target, SeenMap::kBlock);  // reached, or never will be
    }
    return found();
}

// Explores what was not seen yet, then the whole level once more: what is looked for may have come since.
bool Bot::search(const std::function<bool()>& found) {
    if (explore(found)) return true;
    const int here = level;
    map(here).seen = SeenMap(map(here).grid);
    return explore(found) && level == here;
}

// ---- Between levels -----------------------------------------------------------------------------------------------------

bool Bot::hasWaypoint(int levelId) {
    BotLevelInfo info;
    return bot_level_info(levelId, &info) && info.waypoint >= 0 && bot_waypoint_active(game, name, info.waypoint) == 1;
}

void Bot::goTo(int targetLevel) {
    std::map<std::pair<int, int>, int> tries;
    while (level != targetLevel) {
        // A waypoint on the way is always taken: the next game starts from there.
        BotLevelInfo info;
        if (!inTown() && bot_level_info(level, &info) && info.waypoint >= 0 && !hasWaypoint(level) && !skippedWaypoints_.count(level)) {
            const int here = level;
            skippedWaypoints_.insert(here);  // one try per game
            Cell spot;
            if (bot_level_waypoint(game, name, here, &spot.x, &spot.y)) {
                const BotObject wp = reachWaypoint();
                if (wp.id && until([&] { return hasWaypoint(here); }, 4 * kSecond, [&] { bot_interact(BOT_UNIT_OBJECT, wp.id); })) {
                    say("travel", "waypoint of level %d taken", here);
                    bot_take_waypoint(wp.id, 0);  // closes the menu
                }
            }
            continue;
        }
        const auto closed = [&](int a, int b) { return closedLinks_.count({a, b}) > 0; };
        const std::vector<Hop> hops = route(level, targetLevel, [&](int l) { return hasWaypoint(l); }, closed);
        if (hops.empty()) {
            if (targetLevel == townOf(act()) && openPortalHome()) return;
            throw Failed{"no route from level " + std::to_string(level) + " to " + std::to_string(targetLevel)};
        }
        const Hop hop = hops.front();
        const int from = level;
        if (++tries[{from, hop.to}] > (hop.kind == HOP_WALK ? 12 : 5))  // a fight at a border crosses it back and forth
            throw Failed{"level " + std::to_string(hop.to) + " cannot be reached from level " + std::to_string(from)};
        say("travel", "level %d to %d: %zu hops, now %s to %d", from, targetLevel, hops.size(),
            hop.kind == HOP_WAYPOINT ? "waypoint"
            : hop.kind == HOP_PORTAL ? "portal"
                                     : "on foot",
            hop.to);
        if (hop.kind == HOP_WAYPOINT)
            rideWaypoint(hop.to);
        else if (hop.kind == HOP_PORTAL)
            takePortal(hop.object, hop.to);
        else
            walkInto(hop.to);
    }
}

BotObject Bot::reachWaypoint() {
    static BotObject o[kMaxObjects];
    BotObject wp = {};
    const auto inView = [&] {
        const int n = bot_objects(game, name, 60, o, kMaxObjects);
        for (int i = 0; i < n; i++)
            if (bot_object_is_waypoint(o[i].classId)) return wp = o[i], true;
        return false;
    };
    Cell spot;
    if (!inView() && bot_level_waypoint(game, name, level, &spot.x, &spot.y)) walkTo(spot, 5);
    if (!inView() && !explore(inView)) return BotObject{};
    return walkTo({wp.x, wp.y}, 4) ? wp : BotObject{};
}

void Bot::rideWaypoint(int to) {
    const int from = level;
    const BotObject wp = reachWaypoint();
    if (!wp.id) throw Failed{"the waypoint of level " + std::to_string(from) + " was not found"};
    for (int i = 0; i < 3 && level == from; i++) {
        bot_interact(BOT_UNIT_OBJECT, wp.id);  // opens its menu
        wait(15);
        bot_take_waypoint(wp.id, to);
        until([&] { return level != from; }, 3 * kSecond);
    }
}

void Bot::takeWaypointOf(int targetLevel) {
    if (hasWaypoint(targetLevel)) return;
    goTo(targetLevel);
    const BotObject wp = reachWaypoint();
    if (!wp.id || !until([&] { return hasWaypoint(targetLevel); }, 8 * kSecond, [&] { bot_interact(BOT_UNIT_OBJECT, wp.id); }))
        throw Failed{"the waypoint of level " + std::to_string(targetLevel) + " was not activated"};
    say("travel", "waypoint of level %d taken", targetLevel);
    bot_take_waypoint(wp.id, 0);
}

void Bot::takePortal(int objectClass, int targetLevel) {
    const BotObject portal = reachObject(objectClass, 4);
    if (!until([&] { return level == targetLevel; }, 15 * kSecond, [&] { bot_interact(BOT_UNIT_OBJECT, portal.id); }))
        throw Failed{"the portal (object class " + std::to_string(objectClass) + ") did not lead to level " + std::to_string(targetLevel)};
}

void Bot::walkInto(int next) {
    map(level);  // builds the rooms: the exits then have the exact place of the stairs
    BotLevelExit exits[32];
    const int n = bot_level_exits(game, name, level, exits, 32);
    const BotLevelExit* best = nullptr;
    for (int i = 0; i < n; i++)
        if (exits[i].toLevel == next && (!best || distance(pos(), {exits[i].x, exits[i].y}) < distance(pos(), {best->x, best->y})))
            best = &exits[i];
    if (!best) {
        std::string found;
        for (int i = 0; i < n; i++) found += " " + std::to_string(exits[i].toLevel) + (exits[i].hasWarp ? "s" : "b");
        say("travel", "%d exits of level %d:%s", n, level, found.c_str());
    }
    if (best && best->hasWarp) return useStairs({best->x, best->y}, next, best->warpClass);
    crossBorder(next);
}

void Bot::useStairs(Cell near, int next, int warpClass) {
    const int from = level;
    walkTo(near, 5);
    if (level != from) return;
    BotObject w[32];
    const int n = bot_warp_units(game, name, 60, w, 32);
    const BotObject* stairs = nullptr;
    for (int i = 0; i < n; i++) {  // the one of the exit, else the nearest
        if (distance({w[i].x, w[i].y}, near) > 45) continue;
        const bool exact = w[i].classId == warpClass, had = stairs && stairs->classId == warpClass;
        if (!stairs || exact > had || (exact == had && distance({w[i].x, w[i].y}, near) < distance({stairs->x, stairs->y}, near)))
            stairs = &w[i];
    }
    if (!stairs) {
        say("travel", "no stairs in view near (%d,%d) in level %d (%d in view)", near.x, near.y, from, n);
        wait(kSecond);
        return;
    }
    // From up to 50 cells the server walks the character to them, in a straight line: when that does not work, closer first.
    const uint32_t id = stairs->id;
    const Cell at{stairs->x, stairs->y};
    for (int i = 0; i < 4 && level == from; i++) {
        if (hostileWithin(8)) clear(12);
        if (i) {
            if (i > 1) bot_move_to(at.x + rand() % 13 - 6, at.y + rand() % 13 - 6), wait(kSecond);
            walkTo(at, i == 1 ? 3 : 5, QUIET);
        }
        until([&] { return level != from; }, 4 * kSecond, [&] { bot_interact(BOT_UNIT_WARP, id); });
    }
    if (level == from) say("travel", "the stairs at (%d,%d) do not react, standing at (%d,%d)", at.x, at.y, me.x, me.y);
    if (level != from && level != next) say("travel", "the stairs to %d led to %d", next, level);
}

// Levels that touch: plan over the maps of both, up to a cell inside the next one.
void Bot::crossBorder(int next) {
    const int from = level;
    int ax, ay, aw, ah, bx, by, bw, bh;
    if (levelRect(from, &ax, &ay, &aw, &ah) && levelRect(next, &bx, &by, &bw, &bh)) {
        const bool apart = bx > ax + aw + 5 || ax > bx + bw + 5 || by > ay + ah + 5 || ay > by + bh + 5;
        if (!apart) {
            const LevelMap& there = map(next);
            Grid both(std::min(ax, bx), std::min(ay, by), std::max(ax + aw, bx + bw) - std::min(ax, bx),
                      std::max(ay + ah, by + bh) - std::min(ay, by));
            both.merge(map(from).grid);
            both.merge(there.grid);
            const bool overlap = bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
            // Inside the next level by a few cells. Where the rectangles overlap (the Barracks and the Outer Cloister), only
            // the next level's own rooms count.
            const Grid mine = map(from).grid;
            const auto inside = [&](Cell c) {
                return c.x >= bx + 5 && c.y >= by + 5 && c.x < bx + bw - 5 && c.y < by + bh - 5 &&
                       (!overlap || (there.grid.roomy(c) && mine.at(c) == 0));
            };
            // A few steps further than the border: on the line itself the next move can lead straight back.
            int enteredAt = 0;
            const auto across = [&] {
                if (level != next) return enteredAt = 0, false;
                if (!enteredAt) enteredAt = frame;
                return inside(pos()) || frame - enteredAt > 3 * kSecond;
            };
            if (follow(both, inside, across, avoidFights_ ? QUIET : FIGHT, {next}) || level != from) return;
            if (there.whole) {
                // Stopped on the way, by monsters most of the time: the next try goes on from here.
                if (!both.path(pos(), inside, true).empty()) return;
                // In the jungle a pocket of this level can open to the rest of it only through the level before.
                std::set<int> through{next};
                int x0 = both.x0(), y0 = both.y0(), x1 = x0 + both.width(), y1 = y0 + both.height();
                for (const auto& known : maps_) {
                    const Grid& g = known.second.grid;
                    if (known.first == next || known.first == from || !known.second.whole || g.x0() > ax + aw || ax > g.x0() + g.width() ||
                        g.y0() > ay + ah || ay > g.y0() + g.height())
                        continue;
                    through.insert(known.first);
                    x0 = std::min(x0, g.x0()), y0 = std::min(y0, g.y0());
                    x1 = std::max(x1, g.x0() + g.width()), y1 = std::max(y1, g.y0() + g.height());
                }
                Grid wide(x0, y0, x1 - x0, y1 - y0);
                for (const int l : through) wide.merge(maps_[l].grid);
                wide.merge(map(from).grid);
                if (!wide.path(pos(), inside, true).empty()) {
                    say("travel", "from here the way from level %d to %d leads through another level", from, next);
                    follow(wide, inside, across, avoidFights_ ? QUIET : FIGHT, through);
                    return;
                }
                say("travel", "no way over the border from level %d to %d on the map", from, next);
            } else {  // not seen yet: look around here, the border shows up
                int lookedAt = frame;
                explore([&] {
                    if (level != from) return true;
                    if (frame - lookedAt < 2 * kSecond) return false;
                    lookedAt = frame;
                    both.merge(map(from).grid);
                    both.merge(there.grid);
                    return !both.path(pos(), inside, true).empty();
                });
                return;
            }
        }
    }
    // No such border here. Without the list of exits (bot_level_exits failed), try the stairs in view one after the other.
    BotObject w[32];
    BotObject pick = {};
    BotLevelExit unused[1];
    const auto untried = [&] {
        const int n = bot_warp_units(game, name, 200, w, 32);
        for (int i = 0; i < n; i++)
            if (!triedWarps_.count({w[i].x, w[i].y})) return pick = w[i], true;
        return false;
    };
    if (bot_level_exits(game, name, from, unused, 1) <= 0 && explore(untried)) {
        triedWarps_.insert({pick.x, pick.y});
        useStairs({pick.x, pick.y}, next);
        if (level == next) triedWarps_.erase({pick.x, pick.y});
        return;
    }
    say("travel", "levels %d and %d do not meet in this game", from, next);
    closedLinks_.insert({from, next});
    closedLinks_.insert({next, from});
}

void Bot::goHome() {
    if (inTown()) return;
    if (!avoidFights_ && openPortalHome()) return;  // next to town and saving: on foot, a new portal would close the one to the boss
    goTo(townOf(act()));
}
