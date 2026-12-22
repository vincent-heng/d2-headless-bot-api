#include "build.h"

#include <algorithm>
#include <set>

int nextStat(const std::vector<StatGoal>& goals, const std::function<int(StatId)>& value) {
    for (const StatGoal& g : goals)
        if (value(g.stat) < g.value) return g.stat;
    return -1;
}

int skillRowLevel(int row) { return row == 1 ? 1 : row >= 2 && row <= 6 ? (row - 1) * 6 : 0; }

int nextSkill(const std::vector<SkillGoal>& goals, const std::map<int, int>& known, int charLevel,
              const std::function<int(int)>& requiredLevel, const std::vector<int>& refused) {
    for (const SkillGoal& g : goals) {
        const auto k = known.find(g.skill);
        const int have = k == known.end() ? 0 : k->second, need = requiredLevel(g.skill);
        if (have >= g.points || need <= 0 || charLevel < need + have) continue;
        if (std::find(refused.begin(), refused.end(), g.skill) == refused.end()) return g.skill;
    }
    return -1;
}

const Attack* chooseAttack(const std::vector<Attack>& attacks, const AttackSituation& s) {
    for (const Attack& a : attacks) {
        const auto k = s.levels.find(a.skill);
        if (k == s.levels.end() || k->second < 1 || s.mana < a.mana || (a.nearOnly && s.distance > a.range)) continue;
        bool immune = s.res != nullptr;
        for (int i = 0; i < 6 && immune; i++)
            if ((a.damage & (1 << i)) && s.res[i] < 100) immune = false;
        if (immune) continue;
        const int casts = a.byPack ? std::min(a.burst, 1 + s.pack / 2) : a.burst;
        if (a.burst && s.castsWithin && s.castsWithin(a.skill, a.burstSeconds) >= casts) continue;
        return &a;
    }
    return nullptr;
}

bool isQuestItem(const std::string& code) {
    static const std::set<std::string> quest = {
        "bks", "bkd", "leg", "hdm",                // Act 1: Scroll of Inifuss (two states), Wirt's Leg, Horadric Malus
        "ass", "box", "tr1", "msf", "vip", "hst",  // Act 2: Book of Skill, cube, scroll, Staff of Kings, Viper Amulet, Horadric Staff
        "j34", "g34", "d33", "g33", "bbb", "xyz",  // Act 3: figurine, golden bird, Gidbinn (two), Lam Esen's Tome, Potion of Life
        "qey", "qhr", "qbr", "qf1", "qf2",         // Khalim's eye, heart, brain, flail and will
        "mss", "hfh", "ice", "tr2",                // Mephisto's soulstone, Hellforge Hammer, Malah's potion and scroll
    };
    return quest.count(code) > 0;
}

double gearScore(const ClassBuild& b, const BotItem& it) {
    if (!it.slot || it.unid || !it.reqOk || (it.durPct == 0)) return 0;
    if (it.ethereal && it.durPct >= 0) return 0;  // cannot be repaired: it breaks in the middle of a fight
    if (isQuestItem(it.code)) return 0;  // the quests put them on by hand
    const BotAffix& a = it.af;
    double s = 1 + 40 * a.allSkills + 30 * a.classSkills + 0.8 * a.life + 0.4 * a.mana + 0.9 * (a.str + a.dex) + 1.2 * a.vit + 0.5 * a.ene +
               1.4 * (a.resFire + a.resCold + a.resLight) + 0.3 * a.resPois + 0.8 * a.frw + 0.5 * a.fhr + 2 * a.lifeLeech +
               2 * a.manaLeech + 0.03 * a.gf + 0.05 * a.mf;
    for (int i = 0; i < a.nSkills; i++)
        for (const Attack& at : b.attacks)
            if (at.skill == a.skillId[i]) s += 10 * a.skillLvl[i];
    if (it.slot == 4) {
        if (!b.weapons.empty() && std::find(b.weapons.begin(), b.weapons.end(), it.code) == b.weapons.end()) return 0;
        if (it.wclass != BOT_WEAPON_MELEE && b.weapons.empty()) return 0;  // a bow or a throwing weapon needs its own skills
        if (it.twoHanded && b.shield && b.caster) s *= 0.7;                // a fighter gains more from the damage than from a shield
        s += (b.caster ? 0.2 : 4.0) * (it.minDmg + it.maxDmg) / 2 + (b.caster ? 0.5 * a.fcr : 0.8 * a.ias);
    } else {
        if (it.slot == 5 && !b.shield) return 0;
        s += (b.caster ? 0.15 : 0.3) * it.defence + 0.5 * a.fcr * b.caster + 0.6 * a.ias * !b.caster + 0.5 * a.block + 0.1 * a.toHit * !b.caster;
    }
    return s;
}

bool backpackSpot(const std::vector<BotItem>& items, int w, int h, int* x, int* y) {
    enum { W = 10, H = 4 };
    bool used[H][W] = {};
    for (const BotItem& it : items)
        if (it.loc == BIL_INVENTORY && it.page == 0)
            for (int j = 0; j < std::max(1, it.h); j++)
                for (int i = 0; i < std::max(1, it.w); i++)
                    if (it.y + j >= 0 && it.y + j < H && it.x + i >= 0 && it.x + i < W) used[it.y + j][it.x + i] = true;
    for (int i = 0; i + w <= W; i++)
        for (int j = 0; j + h <= H; j++) {
            bool ok = true;
            for (int dj = 0; dj < h && ok; dj++)
                for (int di = 0; di < w && ok; di++) ok = !used[j + dj][i + di];
            if (!ok) continue;
            if (x) *x = i;
            if (y) *y = j;
            return true;
        }
    return false;
}
