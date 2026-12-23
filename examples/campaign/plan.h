// The plan of the campaign: how the levels connect, the quests in order, where to level up. Pure code, unit tested.
#pragma once
#include <functional>
#include <vector>

// ---- Travel ---------------------------------------------------------------------------------------------------------
enum HopKind { HOP_WALK, HOP_WAYPOINT, HOP_PORTAL };
struct Hop {
    HopKind kind;
    int to;      // level id
    int object;  // HOP_PORTAL: class of the portal object
};
int townOf(int act);  // level id of an act's town
// Shortest route between two levels of one act. hasWaypoint(level): its waypoint is active. closed(a, b): no walking from
// a to b (a link the generated map does not have). Empty when there is none, or from == to.
std::vector<Hop> route(int from, int to, const std::function<bool(int)>& hasWaypoint, const std::function<bool(int, int)>& closed);

// ---- Quests ---------------------------------------------------------------------------------------------------------
struct Quest {
    const char* key;
    int act;
    int id;         // quest record index
    int minLevel;   // character level to have before trying it
    bool required;  // the next act needs it; the others give skill points, stats or experience and may be skipped
    bool claim;     // done only once an NPC has given the reward; otherwise reaching the goal is enough
};
const std::vector<Quest>& questPlan();  // in the order they are played, Baal last
// The first quest left to do, nullptr when Baal is dead. done(q) and skip(q) are asked for each quest; quests of an act
// already left behind (before currentAct) count as skipped.
const Quest* nextQuest(int currentAct, const std::function<bool(const Quest&)>& done, const std::function<bool(const Quest&)>& skip);

// The level to hunt in: the hardest area of the act that a character of this level handles.
int huntingGround(int act, int charLevel);
