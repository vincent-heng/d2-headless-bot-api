// Scenario "movement": walk and run to locations and to units, switch between walking and running, resync the
// position, keep the line busy and ask for a unit update. In the Rogue Encampment.
// Packets: 0x01 0x02 0x03 0x04 0x53 0x54 0x5F 0x0B 0x4B.
#include "common.h"

namespace {
// A goal (x, y) about `d` cells east of the player on a free cell, kept in c.v["gx"], c.v["gy"].
Task pickGoal(int d) {
    return {"pick a free cell " + std::to_string(d) + " cells away", [d](Ctx& c) {
                int fx = 0, fy = 0;
                for (int k = 0; k < 8; k++) {
                    const int dx = k & 1 ? -d : d, dy = (k >> 1) % 2 ? d / 2 : -d / 2;
                    if (freeCellNear(c, c.me.x + dx, c.me.y + dy, 3, &fx, &fy)) {
                        c.v["gx"] = (uint32_t)fx;
                        c.v["gy"] = (uint32_t)fy;
                        return TASK_NEXT;
                    }
                }
                return c.t > 10 ? TASK_FAIL : TASK_RUN;
            }};
}
bool nearGoal(Ctx& c, int r) { return dist2(c.me.x, c.me.y, (int)c.v["gx"], (int)c.v["gy"]) <= (long)r * r; }
bool nearUnit(Ctx& c, int classId, int r) {
    BotMonster m;
    return findMonster(c, classId, &m) && dist2(c.me.x, c.me.y, m.x, m.y) <= (long)r * r;
}
}  // namespace

int main() {
    Scenario s;
    s.push_back(pickGoal(8));
    s.push_back(act("0x01 walk to the cell", [](Ctx& c) { bot_walk_to((int)c.v["gx"], (int)c.v["gy"]); }, 1));
    s.push_back(until("0x01 walked to the cell", [](Ctx& c) { return nearGoal(c, 2); }, kTicksPerSecond * 8));
    s.push_back(pickGoal(10));
    s.push_back(act("0x03 run to the cell", [](Ctx& c) { bot_move_to((int)c.v["gx"], (int)c.v["gy"]); }, 1));
    s.push_back(until("0x03 ran to the cell", [](Ctx& c) { return nearGoal(c, 2); }, kTicksPerSecond * 8));
    // Walking and running: player mode 2 is walk (6 in town), 3 is run. The two packets switch the move under way.
    s.push_back(pickGoal(20));
    s.push_back(act("0x03 start a long run", [](Ctx& c) { bot_move_to((int)c.v["gx"], (int)c.v["gy"]); }, 4));
    s.push_back(act("0x54 stop running", [](Ctx&) { bot_stop_running(); }, 1));
    s.push_back(until("0x54 the character walks", [](Ctx& c) {
        const int mode = bot_self_mode(c.game, c.name);
        return mode == 2 || mode == 6;
    }, 10));
    s.push_back(act("0x53 start running", [](Ctx&) { bot_start_running(); }, 1));
    s.push_back(until("0x53 the character runs", [](Ctx& c) { return bot_self_mode(c.game, c.name) == 3; }, 10));
    s.push_back(wait(kTicksPerSecond * 2));
    // Walk and run to units: Akara, then Kashya; teleport within 20 cells first so the walk is short.
    s.push_back(teleportNear("teleport near Akara", npcAt(kAkara, "akara"), 18, 12));
    s.push_back(act("0x02 walk to Akara", [](Ctx& c) { bot_walk_to_unit(BOT_UNIT_MONSTER, c.v["akara"]); }, 1));
    s.push_back(until("0x02 reached Akara", [](Ctx& c) { return nearUnit(c, kAkara, 5); }, kTicksPerSecond * 10));
    s.push_back(teleportNear("teleport near Kashya", npcAt(kKashya, "kashya"), 18, 12));
    s.push_back(act("0x04 run to Kashya", [](Ctx& c) { bot_run_to_unit(BOT_UNIT_MONSTER, c.v["kashya"]); }, 1));
    s.push_back(until("0x04 reached Kashya", [](Ctx& c) { return nearUnit(c, kKashya, 5); }, kTicksPerSecond * 10));
    // 0x5F: a position 15 to 45 cells away on a reachable cell moves the character at once.
    s.push_back(pickGoal(20));
    s.push_back(act("0x5F sync the position", [](Ctx& c) {
        c.v["x0"] = (uint32_t)c.me.x;
        c.v["y0"] = (uint32_t)c.me.y;
        bot_sync_position((int)c.v["gx"], (int)c.v["gy"]);
    }, 1));
    s.push_back(until("0x5F the server moved the character", [](Ctx& c) { return c.me.x != (int)c.v["x0"] || c.me.y != (int)c.v["y0"]; },
                      kTicksPerSecond * 3, false));
    s.push_back(act("0x0B keepalive", [](Ctx&) { bot_keepalive(); }, 4));
    s.push_back(act("0x4B request an update of the own unit", [](Ctx& c) {
        c.v["n15"] = (uint32_t)c.received[0x15];
        bot_request_unit_update(BOT_UNIT_PLAYER, c.me.uid);
    }, 1));
    // The server answers with the player's position (server packet 0x15, reassign player).
    s.push_back(until("0x4B the server resent the player", [](Ctx& c) { return c.received[0x15] > (int)c.v["n15"]; }, kTicksPerSecond * 2, false));
    s.push_back(until("still in the game", [](Ctx& c) { BotSelf me; return bot_self(c.game, c.name, &me) == 1; }, 5));
    return scenario_main("movement: 0x01 0x02 0x03 0x04 0x53 0x54 0x5F 0x0B 0x4B", s);
}
