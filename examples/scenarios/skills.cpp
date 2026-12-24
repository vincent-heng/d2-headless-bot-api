// Scenario "skills": every way to cast the left and the right skill (on a unit, on a location, held, repeated), the
// skill selection, the hotkeys, the channel stop, and the skill and stat points. In Blood Moor, on Fallen the bot
// spawns next to itself. The skill used is Attack (id 0), which every class has on both hands.
// Packets: 0x3C 0x05 0x06 0x07 0x08 0x09 0x0A 0x0C 0x0D 0x0E 0x0F 0x10 0x11 0x12 0x3B 0x3A 0x51.
#include "common.h"

namespace {
const int kAttack = 0;

// Spawns a Fallen two cells away and keeps its GUID, position and life in c.v.
Task spawnFallen() {
    return {"spawn a Fallen", [](Ctx& c) {
                if (c.t == 0) {
                    // The Fallen left alive gather and hit back: a life pool no level 1 character has keeps it up.
                    bot_set_stat(c.game, c.name, 7, 5000 << 8);
                    bot_set_vitals(c.game, c.name, 5000, -1);
                    bot_set_stat(c.game, c.name, 0, 500);  // strength and dexterity: a level 1 character often misses
                    bot_set_stat(c.game, c.name, 2, 500);
                    uint32_t g = bot_spawn_monster(c.game, c.name, kFallen, 2, 0);
                    if (!g) g = bot_spawn_monster(c.game, c.name, kFallen, 0, 2);
                    c.v["mon"] = g;
                }
                BotMonster m;
                if (c.v["mon"] && findMonster(c, kFallen, &m, 10)) {
                    static BotMonster ms[64];
                    const int n = bot_monsters(c.game, c.name, 10, ms, 64);
                    for (int i = 0; i < n; i++)
                        if (ms[i].id == c.v["mon"]) {
                            c.v["mx"] = (uint32_t)ms[i].x;
                            c.v["my"] = (uint32_t)ms[i].y;
                            c.v["mlife"] = (uint32_t)ms[i].lifeRaw;
                            return TASK_NEXT;
                        }
                }
                return c.t > kTicksPerSecond * 2 ? TASK_FAIL : TASK_RUN;
            }};
}

// The spawned Fallen lost life or died (the attack can miss, so this is a soft check).
bool hurt(Ctx& c) {
    static BotMonster ms[64];
    const int n = bot_monsters(c.game, c.name, 30, ms, 64);
    for (int i = 0; i < n; i++)
        if (ms[i].id == c.v["mon"]) return ms[i].life <= 0 || ms[i].lifeRaw < (int)c.v["mlife"];
    return true;  // gone: killed and removed
}

// The character is in an attack or cast animation (player modes 7 attack 1 .. 18 sequence, PlrMode.txt).
bool swinging(Ctx& c) {
    const int m = bot_self_mode(c.game, c.name);
    return m >= 7 && m <= 18;
}

// One cast on a unit: spawn a target, send the packet again between swings (an attack can miss), check the
// damage (soft), remove the target.
void cast(Scenario& s, const std::string& what, std::function<void(Ctx&)> send) {
    s.push_back(spawnFallen());
    s.push_back({what, [send](Ctx& c) {
                     // A packet sent during a swing restarts it, and the hit frame is never reached: wait for the swing to end.
                     if (c.t % 10 == 0 && !swinging(c)) send(c);
                     return hurt(c) || c.t > kTicksPerSecond * 8 ? TASK_NEXT : TASK_RUN;
                 }});
    s.push_back(until(what + ": the target was hit", hurt, 1, false));
    s.push_back(act("remove the target", [](Ctx& c) { bot_remove_monster(c.game, c.name, c.v["mon"]); }, 6));
}
// One cast on a location (the Fallen's cell): Attack swings at the cell without a unit target, so the check is that
// the character swung (soft).
void castAt(Scenario& s, const std::string& what, std::function<void(Ctx&)> send) {
    s.push_back(spawnFallen());
    s.push_back({what, [what, send](Ctx& c) {
                     if (c.t % 10 == 0) send(c);
                     if (swinging(c)) {
                         check(c, what + ": the character swung", true, false);
                         return TASK_NEXT;
                     }
                     if (c.t < kTicksPerSecond * 3) return TASK_RUN;
                     check(c, what + ": the character swung", false, false);
                     return TASK_NEXT;
                 }});
    s.push_back(act("remove the target", [](Ctx& c) { bot_remove_monster(c.game, c.name, c.v["mon"]); }, 6));
}
int mx(Ctx& c) { return (int)c.v["mx"]; }
int my(Ctx& c) { return (int)c.v["my"]; }
uint32_t mon(Ctx& c) { return c.v["mon"]; }
}  // namespace

int main() {
    Scenario s;
    s.push_back(warpTo(kBloodMoor));
    s.push_back(act("0x3C select Attack on the left hand", [](Ctx&) { bot_select_skill(kAttack, 1, BOT_SKILL_OWNER_SELF); }, 4));
    s.push_back(until("0x3C Attack is on the left hand", [](Ctx& c) {
        BotSelectedSkills k;
        return bot_selected_skills(c.game, c.name, &k) == 1 && k.left == kAttack;
    }, kTicksPerSecond));
    cast(s, "0x06 left skill on the Fallen", [](Ctx& c) { bot_left_skill_on_unit(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x06 bot_attack_unit on the Fallen", [](Ctx& c) { bot_attack_unit(mon(c)); });
    cast(s, "0x07 left skill on the Fallen, shift held", [](Ctx& c) { bot_left_skill_on_unit_hold(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x09 left skill on the Fallen, mouse held", [](Ctx& c) { bot_left_skill_on_unit_repeat(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x0A left skill on the Fallen, shift and mouse held", [](Ctx& c) { bot_left_skill_on_unit_hold_repeat(BOT_UNIT_MONSTER, mon(c)); });
    castAt(s, "0x05 left skill on the Fallen's cell", [](Ctx& c) { bot_left_skill_at(mx(c), my(c)); });
    castAt(s, "0x08 left skill on the Fallen's cell, mouse held", [](Ctx& c) { bot_left_skill_at_repeat(mx(c), my(c)); });
    s.push_back(act("0x3C select Attack on the right hand", [](Ctx&) { bot_select_skill(kAttack, 0, BOT_SKILL_OWNER_SELF); }, 4));
    cast(s, "0x0D right skill on the Fallen", [](Ctx& c) { bot_right_skill_on_unit(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x0E right skill on the Fallen, shift held", [](Ctx& c) { bot_right_skill_on_unit_hold(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x10 right skill on the Fallen, mouse held", [](Ctx& c) { bot_right_skill_on_unit_repeat(BOT_UNIT_MONSTER, mon(c)); });
    cast(s, "0x11 right skill on the Fallen, shift and mouse held", [](Ctx& c) { bot_right_skill_on_unit_hold_repeat(BOT_UNIT_MONSTER, mon(c)); });
    castAt(s, "0x0C right skill on the Fallen's cell", [](Ctx& c) { bot_right_skill_at(mx(c), my(c)); });
    castAt(s, "0x0F right skill on the Fallen's cell, mouse held", [](Ctx& c) { bot_right_skill_at_repeat(mx(c), my(c)); });
    s.push_back(act("0x12 stop a channelled skill", [](Ctx&) { bot_stop_channel_skill(); }, 4));
    s.push_back(act("0x51 put Attack on hotkey F1, left hand", [](Ctx&) { bot_set_hotkey(0, kAttack, 1, BOT_SKILL_OWNER_SELF); }, 4));
    s.push_back(until("0x51 hotkey F1 holds Attack", [](Ctx& c) {
        BotHotkey h[16];
        const int n = bot_hotkeys(c.game, c.name, h, 16);
        for (int i = 0; i < n; i++)
            if (h[i].slot == 0) return h[i].skill == kAttack && h[i].leftHand == 1;
        return false;
    }, kTicksPerSecond));
    s.push_back(act("0x51 clear hotkey F2", [](Ctx&) { bot_set_hotkey(1, -1, 0, BOT_SKILL_OWNER_SELF); }, 4));
    // Points: a level 1 character has none, so the test helper gives one of each.
    s.push_back(act("give one stat point and one skill point", [](Ctx& c) {
        bot_set_stat(c.game, c.name, 4, 1);
        bot_set_stat(c.game, c.name, 5, 1);
    }, 4));
    s.push_back(act("0x3A spend one stat point on vitality", [](Ctx& c) {
        const BotStats st = stats(c);
        c.v["vit"] = (uint32_t)st.vit;
        c.v["statPoints"] = (uint32_t)st.statPoints;
        bot_stat_points(3, 1);
    }, 10));
    s.push_back(until("0x3A vitality went up", [](Ctx& c) { return stats(c).vit == (int)c.v["vit"] + 1; }, 20));
    s.push_back(act("0x3B spend one skill point on a first-row skill", [](Ctx& c) {
        c.v["skillPoints"] = (uint32_t)stats(c).skillPoints;
        // A first-row skill of the Barbarian trees, Bash (126): no prerequisite, level 1.
        bot_skill_point(126);
    }, 10));
    s.push_back(until("0x3B a skill point was spent",
                      [](Ctx& c) { return stats(c).skillPoints + 1 == (int)c.v["skillPoints"]; }, 20));
    return scenario_main("skills: 0x3C 0x05..0x12 0x3A 0x3B 0x51", s);
}
