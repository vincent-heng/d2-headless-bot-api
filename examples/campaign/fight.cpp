// Fighting: which monsters to fight, in which order, with which skill.
//
// An attack is two packets at most: select the skill on a mouse button (0x3C, only when it changes) and use it on the unit or
// the place (0x06, 0x0C, 0x0D). The server walks a melee character into range by itself, but gives up on walls, so the bot
// walks on its own map first.
#include <algorithm>
#include <cstdlib>

#include "bot.h"

namespace {
const int kGiveUpSeconds = 12;  // without hurting the target: it is out of reach, or immune to everything we have
bool dead(const BotMonster& m) { return m.life <= 0 || m.mode == 0 || m.mode == 12; }
bool swinging(int mode) { return mode >= 7 && mode <= 18 && mode != 17; }  // player modes: attacks and casts
}  // namespace

// Monsters worth fighting: hostile ones, no town folk, no scenery. The answer never changes for a unit, so it is kept.
bool Bot::isHostile(const BotMonster& m) {
    const auto unhurt = unhurt_.find(m.type);
    if (unhurt != unhurt_.end() && unhurt->second >= 2 && !uniques_.count(m.id)) return false;
    const auto known = hostileCache_.find(m.id);
    if (known != hostileCache_.end()) return known->second;
    BotMonsterInfo info;
    if (!bot_monster_info(game, name, m.id, &info)) return false;
    const bool scenery = m.type == kBarricade1 || m.type == kBarricade2 || m.type == kBarricade3 || m.type == kBarricadeTower || m.type == kBarricade4 ||
                         m.type == kPrisonDoor || m.type == kBaalOnThrone;
    if (info.special) uniques_.insert(m.id);
    return hostileCache_[m.id] = info.alignment == 0 && !info.npc && !scenery;
}

const std::map<int, int>& Bot::skillLevels() {
    if (frame - levelsAt_ < kSecond) return levels_;
    levelsAt_ = frame;
    BotSkill s[128];
    const int n = bot_skills(game, name, s, 128);
    levels_.clear();
    for (int i = 0; i < n; i++)
        if (!s[i].weaponBlocked && s[i].level + s[i].bonus > 0) levels_[s[i].id] = s[i].level + s[i].bonus;
    return levels_;
}

void Bot::useLeft(int skill) {
    if (leftSkill_ != skill) bot_select_skill(skill, 1, BOT_SKILL_OWNER_SELF);
    leftSkill_ = skill;
}
void Bot::useRight(int skill) {
    if (rightSkill_ != skill) bot_select_skill(skill, 0, BOT_SKILL_OWNER_SELF);
    rightSkill_ = skill;
}

int Bot::castsWithin(int skill, int seconds) const {
    const auto it = casts_.find(skill);
    if (it == casts_.end()) return 0;
    return (int)std::count_if(it->second.begin(), it->second.end(), [&](int f) { return frame - f < seconds * kSecond; });
}

// Uses a skill on a unit, or on a place when there is no target, and waits for the end of the animation.
void Bot::cast(int skill, bool left, const BotMonster* target, Cell at) {
    left ? useLeft(skill) : useRight(skill);
    if (target)
        left ? bot_left_skill_on_unit(BOT_UNIT_MONSTER, target->id) : bot_right_skill_on_unit(BOT_UNIT_MONSTER, target->id);
    else
        left ? bot_left_skill_at(at.x, at.y) : bot_right_skill_at(at.x, at.y);
    std::vector<int>& log = casts_[skill];
    log.push_back(frame);
    if (log.size() > 20) log.erase(log.begin());
    for (int i = 0; i < 6 && !swinging(bot_self_mode(game, name)); i++) tick();
    for (int i = 0; i < 25 && swinging(bot_self_mode(game, name)); i++) tick();
}

void Bot::castBuffs() {
    if (inTown()) return;
    mostLife_ = std::max(mostLife_, me.maxlife);
    if (me.maxlife * 100 < mostLife_ * 85) mostLife_ = me.maxlife, buffAt_.clear();
    const auto& levels = skillLevels();
    for (const Buff& b : build_.buffs) {
        const auto l = levels.find(b.skill);
        if (l == levels.end()) continue;
        if (b.seconds == 0) {  // an aura works while it is the right skill
            useRight(b.skill);
            break;
        }
        const auto last = buffAt_.find(b.skill);
        if ((last != buffAt_.end() && frame - last->second < b.seconds * kSecond) || stats.mana < b.mana + stats.maxmana / 5) continue;
        cast(b.skill, false, nullptr, {me.x + 2, me.y + 2});  // summons need a free cell, spells on oneself do not care
        buffAt_[b.skill] = frame;
    }
}

void Bot::raiseSkeletons() {
    if (!build_.raiseSkeleton || !skillLevels().count(build_.raiseSkeleton) || stats.mana < 10) return;
    static BotMonster m[128];
    const int n = bot_monsters(game, name, 20, m, 128);
    const int alive = (int)std::count_if(m, m + std::max(n, 0), [](const BotMonster& x) { return x.type == kNecroSkeleton && !dead(x); });
    const int points = skillLevels().at(build_.raiseSkeleton), most = points <= 3 ? points : 2 + points / 3;
    if (alive >= std::max(build_.skeletons, most) || castsWithin(build_.raiseSkeleton, 1)) return;
    for (int i = 0; i < n; i++)
        if (dead(m[i]) && m[i].type != kNecroSkeleton && isHostile(m[i])) return cast(build_.raiseSkeleton, false, &m[i], {});
}

// One attack on the target, or a few steps towards it.
bool Bot::attack(const BotMonster& target) {
    AttackSituation s;
    s.levels = skillLevels();
    s.mana = stats.mana;
    s.distance = distance(pos(), {target.x, target.y});
    s.res = target.res;
    if (!bossNear())
        s.pack = (int)std::count_if(hostiles.begin(), hostiles.end(), [&](const BotMonster& m) { return distance({target.x, target.y}, {m.x, m.y}) < 14; });
    s.castsWithin = [&](int skill, int seconds) { return castsWithin(skill, seconds); };
    const Attack* a = chooseAttack(build_.attacks, s);
    if (!a && target.res[0] >= 100) return false;  // nothing left but the weapon, and that does not hurt it
    const Cell at{target.x, target.y};
    const double away = distance(pos(), at);
    int range = a ? a->range : 3;
    if (!a)  // the plain attack of a bow or a crossbow
        for (const BotItem& it : items())
            if (it.loc == BIL_EQUIPPED && it.slot == 4 && (it.wclass == BOT_WEAPON_BOW || it.wclass == BOT_WEAPON_CROSSBOW)) range = 15;

    Grid& grid = map(level).grid;
    const bool sees = grid.clearLine(pos(), at) || away <= 3;
    if (away > range + 1 || !sees) {
        const auto close = [&](Cell c) { return distance(c, at) <= range && (range <= 3 || grid.clearLine(c, at)); };
        std::vector<Cell> path = grid.path(pos(), close, false);
        if (path.empty()) path = grid.path(pos(), close, true);
        if (path.empty()) return false;
        const Cell before = pos(), to = nextStride(grid, pos(), path, 10);
        bot_move_to(to.x, to.y);
        wait(5);
        if (distance(pos(), before) < 1) unstick(4 * kSecond);
        return true;
    }
    // A caster with a monster in its face steps back first, when there is room, one time in three.
    // A boss next to it takes a caster's life in two seconds: away from there first.
    if (build_.caster && ((away < 4 && me.life * 2 < me.maxlife && rand() % 3 == 0) || (away < 9 && bossNear() && rand() % 2 == 0))) {
        const Cell back{me.x + (me.x - target.x) * 3, me.y + (me.y - target.y) * 3};
        if (grid.roomy(back) && grid.clearLine(pos(), back)) {
            bot_move_to(back.x, back.y);
            wait(12);
            return true;
        }
    }
    (a ? skillHits_ : plainHits_)++;
    if (a)
        cast(a->skill, a->leftHand, a->onGround ? nullptr : &target, at);
    else
        cast(0, true, &target, at);
    return true;
}

void Bot::fight(uint32_t id) {
    int lowest = 1 << 30, hurtAt = frame;  // the last time it was hurt, or came closer
    double closest = 1e9;
    bool first = true;
    for (;;) {
        const auto it = std::find_if(hostiles.begin(), hostiles.end(), [&](const BotMonster& m) { return m.id == id; });
        if (it == hostiles.end()) {  // dead, or out of the rooms in view
            static BotMonster m[256];
            const int n = bot_monsters(game, name, 200, m, 256);
            for (int i = 0; i < n; i++)
                if (m[i].id == id && dead(m[i])) kills_++, killedClasses_[m[i].type]++;
            return;
        }
        const BotMonster target = *it;
        if (target.life < lowest) lowest = target.life, hurtAt = frame;
        const double away = distance(pos(), {target.x, target.y});
        if (away < closest - 1) closest = away, hurtAt = frame;
        if (first && build_.curse && target.typeFlags & 0x0e && skillLevels().count(build_.curse) && cursed_.insert(id).second &&
            stats.mana > 10)
            cast(build_.curse, false, &target, {});
        first = false;
        // An army hits much harder on a cursed pack.
        if (build_.curse && build_.raiseSkeleton && skillLevels().count(build_.curse) && away < 20 && !castsWithin(build_.curse, 8) && stats.mana > 15)
            cast(build_.curse, false, &target, {});
        if (homeBelow_ && me.life * 100 < me.maxlife * homeBelow_) throw Failed{"badly hurt"};
        if (needsTown()) {
            if (bossNear()) say("fight", "class %d has %d of %d life left", target.type, target.life, target.maxlife);
            townTrip("in a fight");
            return;
        }
        const int scrolls = count(BIK_TP_SCROLL) + count(BIK_TP_TOME);
        if ((away < 14 && bossNear()) || (away < 25 && inDangerAt(level) && !busyInTown_ && scrolls > 4)) readyPortal();
        castBuffs();
        raiseSkeletons();
        if (!attack(target) || frame - hurtAt > kGiveUpSeconds * kSecond) {
            say("fight", "giving up on monster %u (class %d, life %d, %.0f cells away)", id, target.type, target.life,
                distance(pos(), {target.x, target.y}));
            givenUp_.insert(id);
            if (target.life == target.maxlife && distance(pos(), {target.x, target.y}) <= 4 && ++unhurt_[target.type] == 2)
                say("fight", "class %d cannot be hurt: leaving that kind alone", target.type);
            tick();
            return;
        }
        tick();
        // Something else came much closer meanwhile: that one first.
        if (!hostiles.empty() && hostiles[0].id != id && distance(pos(), {hostiles[0].x, hostiles[0].y}) < 5 &&
            distance(pos(), {target.x, target.y}) > 10)
            return;
    }
}

// Mana comes back by itself, and potions or a scroll cost gold: no new pack is met with an empty bulb.
void Bot::restForMana(int from) {
    const int to = build_.caster ? 85 : 60;
    if (!from) from = build_.caster ? 35 : 20;
    if (inTown() || me.level < 12 || stats.mana * 100 >= stats.maxmana * from) return;
    for (const int since = frame; frame - since < 150 * kSecond && stats.mana * 100 < stats.maxmana * to && !hostileWithin(20);) wait(10);
}

void Bot::clear(int radius) {
    while (hostileWithin(radius)) {
        restForMana();
        if (!hostileWithin(radius)) return;
        // The nearest one, but a shaman within reach first: it raises what was killed.
        const BotMonster* pick = &hostiles[0];
        for (const BotMonster& m : hostiles) {
            BotMonsterInfo info;
            if (distance(pos(), {m.x, m.y}) > radius) break;
            if (bot_monster_info(game, name, m.id, &info) && info.supportCaster) {
                pick = &m;
                break;
            }
        }
        fight(pick->id);
        // The army grows from what just fell, before the next pack comes.
        for (int i = 0; build_.raiseSkeleton && i < 8 && !hostileWithin(12); i++) {
            const int casts = castsWithin(build_.raiseSkeleton, 1);
            raiseSkeletons();
            if (castsWithin(build_.raiseSkeleton, 1) == casts) break;
            wait(kSecond + 2);
        }
        if (homeBelow_) loot(12);  // the fight may be broken off any time
    }
}

void Bot::kill(int classId, bool uniqueOnly) {
    const int before = killedClasses_[classId];
    BotMonster boss = {};
    const auto inView = [&] {
        if (!uniqueOnly && killedClasses_[classId] > before) return true;
        static BotMonster m[256];
        const int n = bot_monsters(game, name, 1000, m, 256);
        for (int i = 0; i < n; i++) {
            if (m[i].type != classId) continue;
            BotMonsterInfo info;
            if (uniqueOnly && !(bot_monster_info(game, name, m[i].id, &info) && info.special)) continue;
            boss = m[i];
            return true;
        }
        return false;
    };
    for (int guard = 0; guard < 400; guard++) {
        if (!uniqueOnly && killedClasses_[classId] > before) break;
        Cell spot;
        if (!inView() && presetSpot(BOT_UNIT_MONSTER, classId, &spot)) walkTo(spot, 10);
        // One that was seen before has only moved while the bot was in town.
        for (int i = 0; i < 3 && boss.id && !inView(); i++) {
            const Cell last{boss.x, boss.y};
            map(level).seen = SeenMap(map(level).grid);
            walkTo(last, 10);
            if (explore(inView)) break;
        }
        if (!inView() && !explore(inView))
            throw Failed{"monster class " + std::to_string(classId) + " not found in level " + std::to_string(level)};
        if (!boss.id) break;  // killed on the way
        if (dead(boss)) break;
        if (guard % 20 == 0) say("fight", "class %d at (%d,%d), life %d/%d", classId, boss.x, boss.y, boss.life, boss.maxlife);
        givenUp_.erase(boss.id);  // a quest target is never given up on
        hostileCache_[boss.id] = true;
        if (distance(pos(), {boss.x, boss.y}) > 20) walkTo({boss.x, boss.y}, 14);
        tick();
        const uint32_t id = boss.id;
        if (std::any_of(hostiles.begin(), hostiles.end(), [&](const BotMonster& m) { return m.id == id; })) fight(id);
        boss = {};
    }
    if (boss.id && !dead(boss)) throw Failed{"monster class " + std::to_string(classId) + " would not die"};
    say("fight", "class %d is dead", classId);
}

void Bot::clearLevel(const std::function<bool()>& done) {
    const int here = level, kInView = 35;
    for (int pass = 0; pass < 2; pass++) {
        while (explore([&] { return done() || hostileWithin(kInView); })) {
            if (done()) return;
            clear(kInView);
            loot(20);
            restForMana();
        }
        if (level != here) throw Failed{"left the level that was to be cleared"};
        givenUp_.clear();
        map(level).seen = SeenMap(map(level).grid);  // the second pass looks for what the first one left
    }
}
