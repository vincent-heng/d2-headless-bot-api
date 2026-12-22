// Scenario "merc": hire a Rogue Scout from Kashya, order it to a cell and onto a unit, give it a helm and take the
// helm back, give it a potion, and ask Kashya to revive it while it lives (refused). In the Rogue Encampment.
// Kashya hires only to characters of level 8 or more (until the Blood Raven quest is done): with the level 1 saves the
// packets are sent and refused, and the checks that need a mercenary are soft. Run it with a level 8+ character
// (BOT_D2S=<save> scripts/run_scenario.sh merc) to check them.
// Packets: 0x36 0x47 0x46 0x61 0x26 (merc variant) 0x62, with 0x13 0x2F 0x38 0x30 to open and close Kashya.
#include "common.h"

namespace {
// A check that is hard when the character can hire (level 8 or more), soft otherwise.
Task mercUntil(const std::string& name, std::function<bool(Ctx&)> pred, int timeout) {
    return {name, [name, pred, timeout](Ctx& c) {
                const bool hard = c.me.level >= 8;
                if (pred(c)) {
                    check(c, name, true, hard);
                    return TASK_NEXT;
                }
                if (c.t < timeout) return TASK_RUN;
                check(c, name, false, hard);
                return hard ? TASK_FAIL : TASK_NEXT;
            }};
}
bool mercOf(Ctx& c, BotMerc* m) { return bot_merc(c.game, c.name, m) == 1 && m->has; }
int mercItemCount(Ctx& c) {
    BotItem is[16];
    return bot_merc_items(c.game, c.name, is, 16);
}
}  // namespace

int main() {
    Scenario s;
    s.push_back(setGold(10000));  // at most level x 10000 in the bags (see trade.cpp)
    s.push_back(teleportNear("teleport next to Kashya", npcAt(kKashya, "kashya"), 3));
    openNpc(s, "kashya", kMenuHire);
    s.push_back(until("0x38 Kashya lists mercenaries", [](Ctx& c) {
        BotMercOffer o[16];
        const int n = bot_merc_offers(c.game, c.name, c.v["kashya"], o, 16);
        if (n <= 0) return false;
        int best = 0;
        for (int i = 1; i < n; i++)
            if (o[i].cost < o[best].cost) best = i;
        c.v["nameId"] = (uint32_t)o[best].nameId;
        return true;
    }, kTicksPerSecond * 3));
    s.push_back(act("0x36 hire the cheapest mercenary", [](Ctx& c) { bot_hire_merc(c.v["kashya"], (int)c.v["nameId"]); }, 1));
    s.push_back(mercUntil("0x36 the mercenary is hired", [](Ctx& c) {
        BotMerc m;
        if (!mercOf(c, &m)) return false;
        c.v["merc"] = m.id;
        return true;
    }, kTicksPerSecond * 3));
    s.push_back(act("0x62 revive a living mercenary: refused", [](Ctx& c) { bot_revive_merc(c.v["kashya"]); }, 6));
    s.push_back(act("0x30 close Kashya", [](Ctx& c) { bot_npc_close(c.v["kashya"]); }, 8));
    s.push_back(wait(kTicksPerSecond));
    s.push_back(act("0x47 send the mercenary to a cell", [](Ctx& c) {
        // With no mercenary (level below 8) the packet still goes out, with GUID 0, and the server refuses it.
        BotMerc m = {};
        if (mercOf(c, &m)) {
            c.v["mx"] = (uint32_t)m.x;
            c.v["my"] = (uint32_t)m.y;
        }
        int fx = c.me.x + 8, fy = c.me.y;
        freeCellNear(c, c.me.x + 8, c.me.y, 4, &fx, &fy);
        bot_merc_move(m.id, fx, fy);
    }, 1));
    s.push_back(until("0x47 the mercenary moved", [](Ctx& c) {
        BotMerc m;
        return mercOf(c, &m) && (m.x != (int)c.v["mx"] || m.y != (int)c.v["my"]);
    }, kTicksPerSecond * 4, false));
    s.push_back(act("0x46 send the mercenary to Kashya", [](Ctx& c) { bot_merc_interact(c.v["merc"], BOT_UNIT_MONSTER, c.v["kashya"]); }, 12));
    // Helm: a Cap ("cap") from the ground, on the cursor, onto the mercenary's head, then back to the cursor.
    s.push_back(dropCode("cap", 2, "cap"));
    s.push_back(pickUp("cap", true));
    s.push_back(act("0x61 give the cursor helm to the mercenary", [](Ctx& c) {
        c.v["mercItems"] = (uint32_t)mercItemCount(c);
        bot_merc_item(kBodyHead);
    }, 1));
    s.push_back(mercUntil("0x61 the mercenary wears the helm", [](Ctx& c) { return mercItemCount(c) > (int)c.v["mercItems"]; }, kTicksPerSecond * 3));
    s.push_back(mercUntil("bot_merc_items names the helm", [](Ctx& c) {
        BotItem is[16];
        const int n = bot_merc_items(c.game, c.name, is, 16);
        for (int i = 0; i < n; i++)
            if (strcmp(is[i].code, "cap") == 0) return strstr(is[i].name, "Cap") != nullptr;
        return false;
    }, kTicksPerSecond));
    s.push_back(act("0x61 take the helm back to the cursor", [](Ctx&) { bot_merc_item(kBodyHead); }, 1));
    // The engine gives the item a new GUID when it leaves the mercenary: look for the code.
    s.push_back(mercUntil("0x61 the helm is on the cursor", [](Ctx& c) {
        BotItem it;
        if (!cursorItem(c, &it) || strcmp(it.code, "cap") != 0) return false;
        c.v["cap"] = it.id;
        return true;
    }, kTicksPerSecond * 3));
    s.push_back(act("0x17 drop the helm", [](Ctx& c) {
        BotItem it;
        if (cursorItem(c, &it)) bot_drop_cursor_item(it.id);
    }, 8));
    // Potion for the mercenary: a minor healing potion from the ground goes to the belt, then to the mercenary.
    s.push_back(dropCode("hp1", 2, "potion"));
    s.push_back(pickUp("potion", false));
    s.push_back(act("0x26 give the potion to the mercenary", [](Ctx& c) { bot_use_potion_on_merc(c.v["potion"]); }, 1));
    s.push_back(until("0x26 the potion was used", [](Ctx& c) {
        BotItem it;
        return !findItem(c, c.v["potion"], &it);
    }, kTicksPerSecond * 3, false));
    return scenario_main("merc: 0x36 0x47 0x46 0x61 0x26 0x62", s);
}
