// Scenario "waypoint_respawn": activate the Cold Plains waypoint, travel back to the Rogue Encampment through it, then
// die in Blood Moor and respawn in town.
// Packets: 0x49 0x41, with 0x13.
#include "common.h"

namespace {
std::function<bool(Ctx&, int*, int*)> waypointAt(const char* key) {
    return [key](Ctx& c, int* x, int* y) {
        static BotObject os[256];
        const int n = bot_objects(c.game, c.name, 400, os, 256);
        for (int i = 0; i < n; i++)
            if (isWaypointClass(os[i].classId)) {
                c.v[key] = os[i].id;
                *x = os[i].x;
                *y = os[i].y;
                return true;
            }
        return false;
    };
}
}  // namespace

int main() {
    Scenario s;
    // The town waypoint: open it, then close the menu (level 0).
    s.push_back(teleportNear("teleport next to the town waypoint", waypointAt("wpTown"), 3));
    s.push_back(act("0x13 open the town waypoint", [](Ctx& c) { bot_interact(BOT_UNIT_OBJECT, c.v["wpTown"]); }, 12));
    s.push_back(act("0x49 close the waypoint menu", [](Ctx& c) { bot_take_waypoint(c.v["wpTown"], 0); }, 6));
    // Cold Plains: activate its waypoint, travel to town.
    s.push_back(warpTo(kColdPlains));
    s.push_back(teleportNear("teleport next to the Cold Plains waypoint", waypointAt("wp"), 3));
    s.push_back(act("0x13 activate the Cold Plains waypoint", [](Ctx& c) { bot_interact(BOT_UNIT_OBJECT, c.v["wp"]); }, 12));
    s.push_back(act("0x49 travel to the Rogue Encampment", [](Ctx& c) { bot_take_waypoint(c.v["wp"], kTown); }, 1));
    s.push_back(until("0x49 the character is in town", [](Ctx& c) { return bot_level_id(c.game, c.name) == kTown; }, kTicksPerSecond * 5));
    // Death and respawn.
    s.push_back(wait(kTicksPerSecond));
    s.push_back(warpTo(kBloodMoor));
    s.push_back({"die to a pack of Fallen", [](Ctx& c) {
                     if (c.t % kTicksPerSecond == 0) {
                         bot_set_vitals(c.game, c.name, 1, -1);
                         for (int k = 0; k < 4; k++) bot_spawn_monster(c.game, c.name, kFallen, k % 2 ? 2 : -2, k < 2 ? 1 : -1);
                     }
                     BotSelf me;
                     if (bot_self(c.game, c.name, &me) && me.life <= 0) return TASK_NEXT;
                     return c.t > kTicksPerSecond * 30 ? TASK_FAIL : TASK_RUN;
                 }});
    // The server takes 0x41 once the death animation is over (player mode 17, dead); send it again each second.
    s.push_back(until("the character lies dead (mode 17)", [](Ctx& c) { return bot_self_mode(c.game, c.name) == 17; }, kTicksPerSecond * 10));
    s.push_back({"0x41 respawn", [](Ctx& c) {
                     if (c.t % kTicksPerSecond == 0) bot_respawn();
                     BotSelf me;
                     const bool ok = bot_self(c.game, c.name, &me) && me.life > 0 && bot_level_id(c.game, c.name) == kTown;
                     if (ok || c.t >= kTicksPerSecond * 8) check(c, "0x41 the character is alive in town", ok);
                     if (ok) return TASK_NEXT;
                     return c.t < kTicksPerSecond * 8 ? TASK_RUN : TASK_FAIL;
                 }});
    return scenario_main("waypoint_respawn: 0x49 0x41", s);
}
