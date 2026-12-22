// Unit tests of the pure parts of the campaign bots (examples/campaign): map searches, build choices, route and quest order.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "campaign/build.h"
#include "campaign/builds.h"
#include "campaign/grid.h"
#include "campaign/ids.h"
#include "campaign/plan.h"

static int g_failures = 0, g_checks = 0;
#define CHECK(cond)                                                                  \
    do {                                                                             \
        g_checks++;                                                                  \
        if (!(cond)) {                                                               \
            g_failures++;                                                            \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                            \
    } while (0)

static const std::vector<ClassBuild>& builds() {
    static const std::vector<ClassBuild> all = {amazonBuild(),    sorceressBuild(), necromancerBuild(), paladinBuild(),
                                                barbarianBuild(), druidBuild(),     assassinBuild()};
    return all;
}

// A free field of 60 x 40 cells at (100, 200) with a wall at x = 130 that leaves a gap of `gap` cells at the bottom.
static Grid walled(int gap) {
    Grid g(100, 200, 60, 40);
    for (int y = 200; y < 240; y++)
        for (int x = 100; x < 160; x++) g.set({x, y}, x == 130 && y < 240 - gap ? 1 : 2);
    return g;
}

static void testGrid() {
    const Cell from{110, 210}, to{150, 210};
    const auto goal = [&](Cell c) { return c == to; };
    const Grid wide = walled(6), narrow = walled(1), shut = walled(0);
    std::vector<Cell> p = wide.path(from, goal, false);
    CHECK(!p.empty() && p.back() == to);
    for (size_t i = 0; i < p.size(); i++) {
        CHECK(wide.at(p[i]) == 2);
        CHECK(distance(i ? p[i - 1] : from, p[i]) < 1.5);  // neighbouring cells
    }
    CHECK(narrow.path(from, goal, false).empty());  // one cell is too narrow for a roomy walk ...
    CHECK(!narrow.path(from, goal, true).empty());  // ... and enough for a thin one
    CHECK(shut.path(from, goal, true).empty());
    CHECK(wide.clearLine(from, {120, 230}));
    CHECK(!wide.clearLine(from, to));
    const Cell step = nextStride(wide, from, p, 14);
    CHECK(distance(from, step) <= 14.01 && distance(from, step) > 1 && wide.clearLine(from, step));

    Grid merged(100, 200, 60, 40);
    CHECK(merged.at(from) == 0);
    merged.merge(wide);
    CHECK(merged.at(from) == 2 && merged.at({130, 210}) == 1);
    const uint8_t unknown[4] = {0, 0, 0, 0};
    merged.merge(110, 210, 2, 2, unknown);
    CHECK(merged.at(from) == 2);  // what is not known does not erase what is
    CHECK(merged.at({0, 0}) == 0);

    SeenMap seen(wide);
    CHECK(!seen.seen(from));
    seen.look(from, 15);
    CHECK(seen.seen(from) && !seen.seen(to));
}

static void testPoints() {
    const std::vector<StatGoal> stats = {{STR, 30}, {VIT, 40}, {STR, 50}};
    int str = 25, vit = 20;
    const auto value = [&](StatId s) { return s == STR ? str : vit; };
    CHECK(nextStat(stats, value) == STR);
    str = 30;
    CHECK(nextStat(stats, value) == VIT);
    vit = 40;
    CHECK(nextStat(stats, value) == STR);
    str = 50;
    CHECK(nextStat(stats, value) == -1);

    CHECK(skillRowLevel(1) == 1 && skillRowLevel(2) == 6 && skillRowLevel(6) == 30 && skillRowLevel(0) == 0 && skillRowLevel(7) == 0);
    const std::vector<SkillGoal> goals = {{36, 2}, {47, 5}, {37, 1}};
    const auto level = [](int skill) { return skill == 47 ? 12 : 1; };
    CHECK(nextSkill(goals, {}, 2, level, {}) == 36);
    CHECK(nextSkill(goals, {{36, 1}}, 1, level, {}) == 37);  // the second point needs level 2
    CHECK(nextSkill(goals, {{36, 2}, {37, 1}}, 11, level, {}) == -1);
    CHECK(nextSkill(goals, {{36, 2}, {37, 1}}, 12, level, {}) == 47);
    CHECK(nextSkill(goals, {{36, 2}}, 12, level, {47}) == 37);  // refused: the next one
}

static void testAttacks() {
    const std::vector<Attack> attacks = {{1, FIRE, 5, 9, true, 2, 10, false, true}, {2, FIRE | PHYSICAL, 18, 6}, {3, COLD, 18, 3}};
    const int none[6] = {}, fireproof[6] = {0, 0, 100, 0, 0, 0}, noFireNoSteel[6] = {100, 0, 110, 0, 0, 0},
              all[6] = {100, 100, 100, 100, 100, 100};
    AttackSituation s;
    s.levels = {{1, 1}, {2, 1}, {3, 1}};
    s.mana = 50;
    s.distance = 4;
    s.res = none;
    int casts = 0;
    s.castsWithin = [&](int, int) { return casts; };
    CHECK(chooseAttack(attacks, s)->skill == 1);
    s.distance = 12;
    CHECK(chooseAttack(attacks, s)->skill == 2);  // the first one is for close range only
    s.distance = 4, casts = 2;
    CHECK(chooseAttack(attacks, s)->skill == 2);  // cast twice in ten seconds already
    casts = 0, s.res = fireproof;
    CHECK(chooseAttack(attacks, s)->skill == 2);  // half of it still hurts
    s.res = noFireNoSteel;
    CHECK(chooseAttack(attacks, s)->skill == 3);
    s.res = all;
    CHECK(chooseAttack(attacks, s) == nullptr);
    s.res = none, s.mana = 4;
    CHECK(chooseAttack(attacks, s)->skill == 3);
    s.mana = 0;
    CHECK(chooseAttack(attacks, s) == nullptr);
    s.mana = 50, s.levels = {};
    CHECK(chooseAttack(attacks, s) == nullptr);
}

static BotItem item(const char* code, int slot, int w, int h) {
    BotItem it = {};
    snprintf(it.code, sizeof it.code, "%s", code);
    it.slot = slot, it.w = w, it.h = h;
    it.reqOk = it.identified = 1;
    it.durPct = 100;
    return it;
}

static void testGear() {
    const ClassBuild barbarian = barbarianBuild(), sorceress = sorceressBuild();
    BotItem axe = item("hax", 4, 1, 3), better = axe, sword = item("ssd", 4, 1, 3), hammer = item("hfh", 4, 2, 3);
    axe.minDmg = 3, axe.maxDmg = 6;
    better.minDmg = 6, better.maxDmg = 12;
    sword.minDmg = 20, sword.maxDmg = 30;
    CHECK(gearScore(barbarian, axe) > 0);
    CHECK(gearScore(barbarian, better) > gearScore(barbarian, axe));
    CHECK(gearScore(barbarian, sword) == 0);  // his skills are for axes
    CHECK(gearScore(sorceress, sword) > 0);
    CHECK(gearScore(sorceress, hammer) == 0 && isQuestItem("hfh") && isQuestItem("box") && !isQuestItem("hax"));
    BotItem heavy = better, broken = better, unknown = better;
    heavy.reqOk = 0, broken.durPct = 0, unknown.unid = 1;
    CHECK(gearScore(barbarian, heavy) == 0 && gearScore(barbarian, broken) == 0 && gearScore(barbarian, unknown) == 0);
    CHECK(gearScore(barbarian, item("hp1", 0, 1, 1)) == 0);

    std::vector<BotItem> bag;
    int x = -1, y = -1;
    CHECK(backpackSpot(bag, 2, 4, &x, &y) && x == 0 && y == 0);
    BotItem armour = item("qui", 3, 2, 3);
    armour.loc = BIL_INVENTORY;
    bag.push_back(armour);
    CHECK(backpackSpot(bag, 2, 2, &x, &y) && x == 2 && y == 0);
    CHECK(backpackSpot(bag, 1, 1, &x, &y) && x == 0 && y == 3);
    for (int i = 1; i < 5; i++) armour.x = 2 * i, bag.push_back(armour);
    CHECK(!backpackSpot(bag, 1, 2, nullptr, nullptr));
    CHECK(backpackSpot(bag, 10, 1, nullptr, nullptr));
    for (BotItem& i : bag) i.loc = BIL_EQUIPPED;
    CHECK(backpackSpot(bag, 10, 4, nullptr, nullptr));  // worn items take no room
}

static void testRoutes() {
    const auto never = [](int) { return false; };
    const auto always = [](int) { return true; };
    // On foot, every level a quest needs can be reached from its town.
    const struct {
        int act, level;
    } goals[] = {
        {1, kDenOfEvil},       {1, kBurialGrounds},  {1, kTristram},        {1, kTowerCellar5},
        {1, kBarracks},        {1, kCatacombs4},     {2, kSewers3},         {2, kHallsOfTheDead3},
        {2, kMaggotLair3},     {2, kClawViper2},     {2, kArcaneSanctuary}, {2, kTombFirst},
        {2, kTombLast},        {3, kRuinedTemple},   {3, kFlayerJungle},    {3, kSpiderCavern},
        {3, kKurastSewers2},   {3, kFlayerDungeon3}, {3, kTravincal},       {3, kDurance3},
        {4, kPlainsOfDespair}, {4, kRiverOfFlame},   {4, kChaosSanctuary},  {5, kFrigidHighlands},
        {5, kFrozenRiver},     {5, kHallsOfVaught},  {5, kArreatSummit},    {5, kThroneOfDestruction},
    };
    for (const auto& g : goals) {
        const std::vector<Hop> hops = route(townOf(g.act), g.level, never, nullptr);
        CHECK(!hops.empty() && hops.back().to == g.level);
        for (const Hop& h : hops) CHECK(h.kind != HOP_WAYPOINT);
    }
    CHECK(route(kRogueEncampment, kRogueEncampment, never, nullptr).empty());
    CHECK(route(kRogueEncampment, kLutGholein, always, nullptr).empty());  // another act
    const auto two = [](int l) { return l == kRogueEncampment || l == kCatacombs2; };
    const std::vector<Hop> ride = route(kRogueEncampment, kCatacombs4, two, nullptr);
    CHECK(ride.size() == 3 && ride[0].kind == HOP_WAYPOINT && ride[0].to == kCatacombs2);
    // A closed link is not used: with the way into the Cold Plains closed, the Den stays reachable and the Stony Field not.
    const auto closed = [](int a, int b) { return (a == kBloodMoor && b == kColdPlains) || (a == kColdPlains && b == kBloodMoor); };
    CHECK(route(kRogueEncampment, kStonyField, never, closed).empty());
    CHECK(route(kRogueEncampment, kDenOfEvil, never, closed).size() == 2);
}

static void testPlan() {
    const std::vector<Quest>& plan = questPlan();
    CHECK(plan.size() == 23 && plan.back().id == kQuestBaal);
    std::set<std::string> keys;
    for (size_t i = 0; i < plan.size(); i++) {
        CHECK(keys.insert(plan[i].key).second);
        CHECK(i == 0 || (plan[i].act >= plan[i - 1].act && plan[i].minLevel >= plan[i - 1].minLevel));
    }
    std::set<int> done, skipped;
    const auto isDone = [&](const Quest& q) { return done.count(q.id) > 0; };
    const auto isSkipped = [&](const Quest& q) { return skipped.count(q.id) > 0; };
    CHECK(nextQuest(1, isDone, isSkipped)->id == kQuestDen);
    done.insert(kQuestDen), skipped.insert(kQuestBloodRaven);
    CHECK(nextQuest(1, isDone, isSkipped)->id == kQuestCain);
    CHECK(nextQuest(2, isDone, isSkipped)->id == kQuestRadament);  // Act 1 is over
    for (const Quest& q : plan) done.insert(q.id);
    CHECK(nextQuest(1, isDone, isSkipped) == nullptr);
    for (int act = 1; act <= 5; act++)
        for (int level = 1; level < 60; level++) CHECK(bot_level_act(huntingGround(act, level)) == act);
    CHECK(huntingGround(1, 1) == kBloodMoor);
}

static void testBuilds() {
    std::set<std::string> names;
    for (const ClassBuild& b : builds()) {
        CHECK(names.insert(b.name).second);
        CHECK(!b.attacks.empty() && !b.skills.empty() && !b.stats.empty());
        std::set<int> learnt;
        for (const SkillGoal& g : b.skills) {
            learnt.insert(g.skill);
            CHECK(g.points >= 1 && g.points <= 20);
        }
        for (const Attack& a : b.attacks)
            CHECK(learnt.count(a.skill) && a.damage && a.range > 0 && a.burst >= 0 && (!a.burst || a.burstSeconds > 0));
        bool aura = false;
        for (const Buff& f : b.buffs) {
            CHECK(learnt.count(f.skill));
            aura = aura || f.seconds == 0;
        }
        if (aura)
            for (const Attack& a : b.attacks) CHECK(a.leftHand);  // the right button holds the aura
        if (b.curse) CHECK(learnt.count(b.curse));
        CHECK(b.stats.back().stat == VIT && b.stats.back().value >= 300);  // points never pile up unspent
    }
    CHECK(names.size() == 7);
}

int main() {
    testGrid();
    testPoints();
    testAttacks();
    testGear();
    testRoutes();
    testPlan();
    testBuilds();
    printf("campaign: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
