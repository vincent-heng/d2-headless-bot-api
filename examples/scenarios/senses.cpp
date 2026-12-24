// Scenario "senses": what a character perceives besides monsters and items. Its states (a shout, a town portal, a curse or a shrine
// read the same way), the skills and hotkeys in its hands, its weapon set, the other players and the pets, the bodies a corpse skill can
// still use, the missiles in flight, what an object is, and the charges of an item. The test helper bot_set_stat gives a level 1
// character the level and the points to learn the skills, which bot_stat_points and bot_skill_point then spend as a player would.
// Meant for the Barbarian (default). Packets: 0x3A 0x3B 0x3C 0x51 0x60 0x06 0x0D 0x0C 0x20.
#include "common.h"

namespace {
enum { kThrow = 2, kHowl = 130, kFindPotion = 131, kShout = 138, kFindItem = 142 };
enum { kStatStr = 0, kStatDex = 2, kStatStatPts = 4, kStatSkillPts = 5, kStatLevel = 12, kStatMana = 8, kStatMaxMana = 9 };

int skillLevel(Ctx& c, int id) {
    BotSkill sk[80];
    const int n = bot_skills(c.game, c.name, sk, 80);
    for (int i = 0; i < n; i++)
        if (sk[i].id == id) return sk[i].level;
    return 0;
}
void learn(Scenario& s, int id, const char* name) {
    s.push_back(act(std::string("0x3B learn ") + name, [id](Ctx&) { bot_skill_point(id); }, 6));
    s.push_back(until(std::string("0x3B ") + name + " is learned", [id](Ctx& c) { return skillLevel(c, id) > 0; }, kTicksPerSecond * 2));
}
bool inState(Ctx& c, int type, uint32_t id, int state) { return bot_has_state(c.game, c.name, type, id, state) == 1; }
bool monsterById(Ctx& c, uint32_t id, BotMonster* out) {
    static BotMonster ms[128];
    const int n = bot_monsters(c.game, c.name, 40, ms, 128);
    for (int i = 0; i < n; i++)
        if (ms[i].id == id) {
            *out = ms[i];
            return true;
        }
    return false;
}
}  // namespace

int main() {
    Scenario s;
    // Level and points, then spend them with the packets a player's clicks send.
    s.push_back(act("give level 30, 20 skill points and 10 stat points", [](Ctx& c) {
        bot_set_stat(c.game, c.name, kStatLevel, 30);
        bot_set_stat(c.game, c.name, kStatSkillPts, 20);
        bot_set_stat(c.game, c.name, kStatStatPts, 10);
        c.v["vit"] = (uint32_t)stats(c).vit;
    }, 4));
    s.push_back(act("0x3A spend 10 points on vitality", [](Ctx&) { bot_stat_points(3, 10); }, 8));
    s.push_back(until("0x3A vitality went up by 10", [](Ctx& c) { return stats(c).vit == (int)c.v["vit"] + 10 && stats(c).statPoints == 0; }, kTicksPerSecond * 2));
    learn(s, kHowl, "Howl");
    learn(s, kShout, "Shout");
    learn(s, kFindPotion, "Find Potion");
    learn(s, kFindItem, "Find Item");

    // Players and pets.
    s.push_back(until("bot_players lists the character", [](Ctx& c) {
        BotPlayer ps[8];
        const int n = bot_players(c.game, c.name, ps, 8);
        return n == 1 && ps[0].id == c.me.uid && ps[0].classId == 4 && ps[0].level == 30 && ps[0].levelId == kTown && ps[0].party == -1 &&
               strcmp(ps[0].name, c.name) == 0 && ps[0].life > 0;
    }, 5));
    s.push_back(until("bot_pets is empty without a mercenary", [](Ctx& c) {
        BotPet p[16];
        return bot_pets(c.game, c.name, p, 16) == 0;
    }, 5));

    // Skills in hand and states.
    s.push_back(act("0x3C Shout on the right button, 0x51 on hotkey F1", [](Ctx&) {
        bot_select_skill(kShout, 0, BOT_SKILL_OWNER_SELF);
        bot_set_hotkey(0, kShout, 0, BOT_SKILL_OWNER_SELF);
    }, 8));
    s.push_back(until("bot_selected_skills reads Shout", [](Ctx& c) {
        BotSelectedSkills k;
        return bot_selected_skills(c.game, c.name, &k) == 1 && k.right == kShout && k.rightItem == BOT_SKILL_OWNER_SELF && k.left >= 0;
    }, kTicksPerSecond));
    s.push_back(until("bot_hotkeys reads F1", [](Ctx& c) {
        BotHotkey k[16];
        const int n = bot_hotkeys(c.game, c.name, k, 16);
        for (int i = 0; i < n; i++)
            if (k[i].slot == 0 && k[i].skill == kShout && !k[i].leftHand) return true;
        return false;
    }, kTicksPerSecond));
    s.push_back(until("no Shout state yet", [](Ctx& c) { return bot_has_state(c.game, c.name, BOT_UNIT_PLAYER, c.me.uid, BOT_STATE_SHOUT) == 0; }, 5));
    s.push_back(warpTo(kBloodMoor));  // war cries are refused in town
    s.push_back(act("fill the mana", [](Ctx& c) { bot_set_stat(c.game, c.name, kStatMana, stats(c).maxmana << 8); }, 4));
    s.push_back({"cast Shout", [](Ctx& c) {
                     if (c.t % kTicksPerSecond == 0) bot_right_skill_at(c.me.x, c.me.y);
                     return inState(c, BOT_UNIT_PLAYER, c.me.uid, BOT_STATE_SHOUT) || c.t > kTicksPerSecond * 5 ? TASK_NEXT : TASK_RUN;
                 }});
    s.push_back(until("bot_unit_states lists Shout with its time left", [](Ctx& c) {
        BotState st[64];
        const int n = bot_unit_states(c.game, c.name, BOT_UNIT_PLAYER, c.me.uid, st, 64);
        for (int i = 0; i < n; i++)
            if (st[i].id == BOT_STATE_SHOUT) return st[i].framesLeft > 0;
        return false;
    }, kTicksPerSecond));

    // The two weapon sets.
    s.push_back(until("bot_weapon_set reads the first set", [](Ctx& c) { return bot_weapon_set(c.game, c.name) == 0; }, 5));
    // The engine ignores 0x60 while a skill is current: a step ends the cast.
    s.push_back(act("0x03 step aside", [](Ctx& c) {
        int x = 0, y = 0;
        if (freeCellNear(c, c.me.x, c.me.y, 4, &x, &y, 3)) bot_move_to(x, y);
    }, kTicksPerSecond * 2));
    s.push_back(act("0x60 swap weapons", [](Ctx&) { bot_weapon_swap(); }, 12));
    s.push_back(until("bot_weapon_set reads the second set", [](Ctx& c) { return bot_weapon_set(c.game, c.name) == 1; }, kTicksPerSecond * 2));
    s.push_back(act("0x60 swap back", [](Ctx&) { bot_weapon_swap(); }, 12));

    // A town portal: where it leads.
    s.push_back(dropCode("tsc", 2, "scroll"));
    s.push_back(pickUp("scroll", false));
    s.push_back(act("0x20 read the town portal scroll", [](Ctx& c) { bot_use_item_at(c.v["scroll"], c.me.x, c.me.y); }, 12));
    s.push_back(until("bot_object_info: the portal leads to town", [](Ctx& c) {
        BotObject o;
        BotObjectInfo info;
        return findObject(c, kObjTownPortal, &o, 40) && bot_object_info(c.game, c.name, o.id, &info) == 1 && info.portalLevel == kTown && info.shrine == -1;
    }, kTicksPerSecond * 3));
    // A shrine: which one.
    s.push_back(act("spawn a shrine", [](Ctx& c) { c.v["shrine"] = bot_spawn_object(c.game, c.name, 77, 3, 3); }, 12));
    s.push_back(until("bot_object_info names the shrine", [](Ctx& c) {
        BotObjectInfo info;
        if (!c.v["shrine"] || bot_object_info(c.game, c.name, c.v["shrine"], &info) != 1) return false;
        printf("[scenario] shrine class %d kind %d\n", info.classId, info.shrine);
        return info.shrine >= 0;
    }, kTicksPerSecond));

    // Corpses: kill a Fallen, read what can use its body, use it.
    s.push_back(act("give strength and dexterity to hit hard", [](Ctx& c) {
        bot_set_stat(c.game, c.name, kStatStr, 500);
        bot_set_stat(c.game, c.name, kStatDex, 500);
        uint32_t g = bot_spawn_monster(c.game, c.name, kFallen, 2, 0);
        if (!g) g = bot_spawn_monster(c.game, c.name, kFallen, 0, 2);
        c.v["mon"] = g;
    }, 8));
    s.push_back(until("a live monster has no corpse bits", [](Ctx& c) {
        BotMonster m;
        return monsterById(c, c.v["mon"], &m) && m.corpse == 0;
    }, kTicksPerSecond));
    s.push_back({"kill the Fallen", [](Ctx& c) {
                     BotMonster m;
                     if (!monsterById(c, c.v["mon"], &m)) return TASK_NEXT;
                     if (m.mode == 12 || c.t > kTicksPerSecond * 20) return TASK_NEXT;
                     if (c.t % 10 == 0) bot_attack_unit(c.v["mon"]);
                     return TASK_RUN;
                 }});
    s.push_back(until("its body can be searched, raised and revived", [](Ctx& c) {
        BotMonster m;
        return monsterById(c, c.v["mon"], &m) && m.corpse == (BOT_CORPSE_SEARCHABLE | BOT_CORPSE_RAISABLE | BOT_CORPSE_REVIVABLE);
    }, kTicksPerSecond * 3));
    s.push_back(act("0x3C select Find Item, fill the mana", [](Ctx& c) {
        bot_select_skill(kFindItem, 0, BOT_SKILL_OWNER_SELF);
        bot_set_stat(c.game, c.name, kStatMana, stats(c).maxmana << 8);
    }, 8));
    s.push_back({"0x0D Find Item on the body", [](Ctx& c) {
                     if (c.t % kTicksPerSecond == 0) bot_right_skill_on_unit(BOT_UNIT_MONSTER, c.v["mon"]);
                     BotMonster m;
                     return !monsterById(c, c.v["mon"], &m) || m.corpse == 0 || c.t > kTicksPerSecond * 8 ? TASK_NEXT : TASK_RUN;
                 }});
    s.push_back(until("the searched body is used up", [](Ctx& c) {
        BotMonster m;
        return monsterById(c, c.v["mon"], &m) && m.corpse == 0 && inState(c, BOT_UNIT_MONSTER, m.id, BOT_STATE_CORPSE_NOSELECT);
    }, kTicksPerSecond));

    // Missiles: throw a javelin.
    s.push_back(dropCode("jav", 2, "jav"));
    s.push_back(pickUp("jav", true));
    s.push_back(act("0x1D put the javelins in the weapon hand", [](Ctx& c) { bot_swap_equipped(c.v["jav"], kBodyRightArm); }, 12));
    s.push_back(act("0x17 drop the hand axe", [](Ctx& c) {
        BotItem it;
        if (cursorItem(c, &it)) bot_drop_cursor_item(it.id);
    }, 8));
    s.push_back(act("0x3C select Throw", [](Ctx&) { bot_select_skill(kThrow, 0, BOT_SKILL_OWNER_SELF); }, 8));
    s.push_back({"0x0C throw and watch the javelin fly", [](Ctx& c) {
                     if (c.t % (kTicksPerSecond * 2) == 0) bot_right_skill_at(c.me.x + 15, c.me.y);
                     BotMissile ms[32];
                     const int n = bot_missiles(c.game, c.name, 40, ms, 32);
                     for (int i = 0; i < n; i++)
                         if (ms[i].ownerType == BOT_UNIT_PLAYER && ms[i].ownerId == c.me.uid) {
                             printf("[scenario] missile class %d at (%d,%d) to (%d,%d) skill %d level %d\n", ms[i].classId, ms[i].x,
                                    ms[i].y, ms[i].targetX, ms[i].targetY, ms[i].skill, ms[i].level);
                             check(c, "bot_missiles lists the character's javelin", ms[i].targetX > c.me.x && ms[i].skill == kThrow);
                             return TASK_NEXT;
                         }
                     if (c.t < kTicksPerSecond * 8) return TASK_RUN;
                     check(c, "bot_missiles lists the character's javelin", false);
                     return TASK_NEXT;
                 }});

    // Charges: magic wands of a high level now and then carry a skill.
    s.push_back(act("level 60, for better wands", [](Ctx& c) { bot_set_stat(c.game, c.name, kStatLevel, 60); }, 4));
    s.push_back({"find a charged wand", [](Ctx& c) {
                     // Experience gained since bot_set_stat puts the level back to what the experience says: set it again.
                     bot_set_stat(c.game, c.name, kStatLevel, 60);
                     for (int k = 0; k < 20; k++) {
                         const uint32_t g = bot_drop_item_code(c.game, c.name, "wnd", 4);
                         if (!g) continue;
                         bot_identify_item(c.game, c.name, g);
                         BotCharge ch[8];
                         const int n = bot_item_charges(c.game, c.name, g, ch, 8);
                         if (n > 0) {
                             printf("[scenario] wand with skill %d level %d, %d/%d charges\n", ch[0].skill, ch[0].level, ch[0].charges, ch[0].max);
                             check(c, "bot_item_charges reads the charges", ch[0].skill > 0 && ch[0].level > 0 && ch[0].charges > 0 && ch[0].charges <= ch[0].max);
                             return TASK_NEXT;
                         }
                         bot_remove_ground_item(c.game, c.name, g);
                     }
                     if (c.t < kTicksPerSecond * 40) return TASK_RUN;
                     check(c, "bot_item_charges reads the charges", false);
                     return TASK_NEXT;
                 }});
    return scenario_main("senses: states, skills in hand, players, corpses, missiles, objects, charges", s);
}
