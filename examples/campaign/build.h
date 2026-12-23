// What makes a class play its own way. Each bot of this folder (amazon.cpp, sorceress.cpp, ...) fills one ClassBuild and
// hands it to campaignMain. The choices made from it (build.cpp) are pure code, unit tested.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "bot_api.h"

// Unspent points go to the first line whose goal is not reached yet. Goals are totals, so a line can come back higher later.
enum StatId { STR = 0, ENE = 1, DEX = 2, VIT = 3 };  // the numbers bot_stat_points takes
struct StatGoal {
    StatId stat;
    int value;
};
struct SkillGoal {
    int skill;
    int points;
};

// Damage types, as bits of BotMonster.res order: a monster at 100 resistance or more to all of an attack's types is immune.
enum DamageType { PHYSICAL = 1 << 0, MAGIC = 1 << 1, FIRE = 1 << 2, LIGHTNING = 1 << 3, COLD = 1 << 4, POISON = 1 << 5 };

struct Attack {
    int skill;              // Skills.txt row
    int damage;             // DamageType bits
    int range;              // cells; 3 or less is melee
    int mana;               // rough cost: below it the next attack of the list is used
    bool onGround = false;  // aimed at the monster's position instead of the monster
    int burst = 0;          // at most this many casts ...
    int burstSeconds = 0;   // ... in this many seconds (traps, spells with a delay); 0 = no limit
    bool leftHand = false;  // cast with the left button, which leaves the right one to an aura
    bool nearOnly = false;  // used when the monster is within range already, never walked up for
    bool byPack = false;    // of the burst, one cast and another for every two monsters around: the mana goes further
};

struct Buff {
    int skill;
    int seconds;  // cast again after this long; 0 = an aura, kept selected on the right button
    int mana;
};

struct ClassBuild {
    const char* name;  // as the save in saves/
    std::vector<StatGoal> stats;
    std::vector<SkillGoal> skills;
    std::vector<Attack> attacks;           // best first; the plain attack is the last resort
    std::vector<Buff> buffs;               // best first; only the first known aura is used
    int curse = 0;                         // cast once on every champion, unique and boss, 0 for none
    int raiseSkeleton = 0, skeletons = 0;  // skill that raises a corpse, and how many to keep
    bool teleport = false;                 // travel with Teleport when the mana allows
    bool caster = false;                   // weapon damage does not matter; keeps a distance from monsters
    std::vector<std::string> weapons;      // item codes of the weapons the skills need; empty = any
    bool shield = true;                    // false: never puts a shield on
    int manaPotions = 4;                   // to carry in the belt, next to health potions
};

// ---- Choices made from a build ---------------------------------------------------------------------------------------
// The next stat to raise, or -1 when every goal is reached. value(stat) is the current base value.
int nextStat(const std::vector<StatGoal>& goals, const std::function<int(StatId)>& value);
// The next skill to learn, or -1. known: hard points by skill. requiredLevel(skill): character level of its first point (0 =
// unknown skill); every further point needs one level more. refused: skills the server did not take at this level.
int nextSkill(const std::vector<SkillGoal>& goals, const std::map<int, int>& known, int charLevel,
              const std::function<int(int)>& requiredLevel, const std::vector<int>& refused);
// Character level a skill tree row asks for (rows 1 to 6: levels 1, 6, 12, 18, 24, 30), 0 for another row.
int skillRowLevel(int row);

struct AttackSituation {
    std::map<int, int> levels;  // usable skills: points and bonus, weapon allowed
    int mana = 0;
    double distance = 0;                                     // to the target, cells
    int pack = 100;                                          // hostile monsters around; many = no reason to save mana
    const int* res = nullptr;                                // BotMonster.res of the target, 6 values
    std::function<int(int skill, int seconds)> castsWithin;  // casts of the skill in the last seconds
};
// The attack to use now; nullptr: plain attack.
const Attack* chooseAttack(const std::vector<Attack>& attacks, const AttackSituation& s);

// How good an item is for this build. 0: do not wear.
double gearScore(const ClassBuild& b, const BotItem& it);
// Items of the quests: never sold, never worn as gear.
bool isQuestItem(const std::string& code);
// True when a w x h item fits into the 10 x 4 backpack; the cell goes to *x, *y when they are not null.
bool backpackSpot(const std::vector<BotItem>& items, int w, int h, int* x, int* y);
