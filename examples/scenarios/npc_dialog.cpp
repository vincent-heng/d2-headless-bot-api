// Scenario "npc_dialog": talk to an NPC (interact, open, dialogue line, close), the quest and intro packets, ask an NPC
// to move, operate a spawned chest, read a quest item, and the Act 2 orifice packet with no orifice (refused). In the
// Rogue Encampment.
// Packets: 0x13 0x2F 0x31 0x30 0x4D 0x40 0x58 0x48 0x59 0x3D 0x3E 0x44.
#include "common.h"

int main() {
    Scenario s;
    s.push_back(teleportNear("teleport next to Warriv", npcAt(kWarriv, "warriv"), 3));
    s.push_back(act("0x13 interact with Warriv", [](Ctx& c) { bot_interact(BOT_UNIT_MONSTER, c.v["warriv"]); }, 8));
    s.push_back(act("0x2F open Warriv's dialogue", [](Ctx& c) {
        c.v["n27"] = (uint32_t)c.received[0x27];
        bot_npc_open(c.v["warriv"]);
    }, 1));
    // The server answers the dialogue start with the NPC's menu (server packet 0x27, NPC info).
    s.push_back(until("0x2F the server sent the NPC menu", [](Ctx& c) { return c.received[0x27] > (int)c.v["n27"]; }, kTicksPerSecond * 2, false));
    s.push_back(act("0x31 the intro line was shown", [](Ctx& c) { bot_npc_dialog(c.v["warriv"], 0); }, 6));
    s.push_back(act("0x4D Warriv's intro was heard", [](Ctx&) { bot_heard_welcome(kWarriv); }, 6));
    s.push_back(act("0x30 close the dialogue", [](Ctx& c) { bot_npc_close(c.v["warriv"]); }, 8));
    s.push_back(act("0x40 ask for the quest log", [](Ctx& c) {
        c.v["n29"] = (uint32_t)c.received[0x29];
        bot_request_quest_status();
    }, 1));
    // Server packet 0x29 carries the quest bits.
    s.push_back(until("0x40 the server resent the quest log", [](Ctx& c) { return c.received[0x29] > (int)c.v["n29"]; }, kTicksPerSecond * 2, false));
    s.push_back(act("0x58 mark the Den of Evil box as seen", [](Ctx&) { bot_quest_seen(1); }, 6));
    s.push_back(act("0x48 no cutscene pending: refused", [](Ctx&) { bot_cutscene_done(); }, 4));
    // 0x59: an NPC within 50 cells walks to a point.
    s.push_back(act("0x59 ask Warriv to move", [](Ctx& c) {
        BotMonster m;
        if (!findMonster(c, kWarriv, &m)) return;
        c.v["wx"] = (uint32_t)m.x;
        c.v["wy"] = (uint32_t)m.y;
        int fx = 0, fy = 0;
        if (freeCellNear(c, m.x, m.y, 6, &fx, &fy, 4)) bot_move_npc(BOT_UNIT_MONSTER, m.id, fx, fy);
    }, 1));
    s.push_back(until("0x59 Warriv moved", [](Ctx& c) {
        BotMonster m;
        return findMonster(c, kWarriv, &m) && (m.x != (int)c.v["wx"] || m.y != (int)c.v["wy"]);
    }, kTicksPerSecond * 4, false));
    // 0x3D operates an object within 10 cells (doors): a spawned chest takes the packet.
    s.push_back(act("spawn a chest", [](Ctx& c) { c.v["chest"] = bot_spawn_object(c.game, c.name, BOT_OBJECT_CHEST, 2, 0); }, 6));
    s.push_back(until("chest spawned", [](Ctx& c) { return c.v["chest"] != 0; }, 1));
    s.push_back(act("0x3D operate the chest", [](Ctx& c) { bot_activate_object(c.v["chest"]); }, 8));
    s.push_back(act("0x13 open the chest", [](Ctx& c) { bot_interact(BOT_UNIT_OBJECT, c.v["chest"]); }, 1));
    s.push_back(until("0x13 the chest opened", [](Ctx& c) {
        static BotObject os[64];
        const int n = bot_objects(c.game, c.name, 20, os, 64);
        for (int i = 0; i < n; i++)
            if (os[i].id == c.v["chest"]) return os[i].mode != 0;
        return false;
    }, kTicksPerSecond * 3));
    // Quest item: the Scroll of Inifuss ("bks"), read from the bags.
    s.push_back(dropCode("bks", 2, "scroll"));
    s.push_back(pickUp("scroll", false, false));
    s.push_back(act("0x3E read the quest scroll", [](Ctx& c) { bot_read_quest_item(c.v["scroll"]); }, 10));
    s.push_back(act("0x44 staff into an orifice that is not there: refused", [](Ctx& c) { bot_staff_in_orifice(c.v["chest"], 0, 2); }, 6));
    s.push_back(until("still in the game", [](Ctx& c) { BotSelf me; return bot_self(c.game, c.name, &me) == 1; }, 5));
    return scenario_main("npc_dialog: 0x13 0x2F 0x31 0x30 0x4D 0x40 0x58 0x48 0x59 0x3D 0x3E 0x44", s);
}
