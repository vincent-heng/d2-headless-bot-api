// Barbarian: a bot that plays Normal difficulty from level 1 to Baal.
//
// One axe, with a shield when it takes one hand: Bash, then Concentrate, which nothing interrupts, and Berserk for the monsters that shrug off
// physical damage. The war cries double as armour and life for the whole party.
#include "builds.h"

ClassBuild barbarianBuild() {
    ClassBuild b;
    b.name = "Barbarian";
    enum {
        Bash = 126,
        AxeMastery = 128,
        Howl = 130,
        Shout = 138,
        Stun = 139,
        Concentrate = 144,
        IronSkin = 145,
        BattleOrders = 149,
        Berserk = 152,
        NaturalResistance = 153
    };
    b.stats = {{STR, 45}, {VIT, 40}, {DEX, 35}, {STR, 65}, {ENE, 25}, {VIT, 90}, {DEX, 45}, {STR, 85}, {VIT, 300}};
    b.skills = {
        {Bash, 4},         {AxeMastery, 3},        {Howl, 1},    {Shout, 1},        {Stun, 1},          {Concentrate, 6}, {IronSkin, 1},
        {BattleOrders, 6}, {NaturalResistance, 2}, {Berserk, 3}, {Concentrate, 20}, {BattleOrders, 20}, {AxeMastery, 20}};
    b.attacks = {{Concentrate, PHYSICAL, 3, 2}, {Bash, PHYSICAL, 3, 2}, {Berserk, MAGIC, 3, 4}};
    b.buffs = {{BattleOrders, 80, 7}};  // Shout costs as much and lasts 20 seconds
    b.manaPotions = 8;
    b.weapons = {"hax", "axe", "2ax", "mpi", "wax", "9ha", "9ax", "92a", "9mp", "9wa",
                 "lax", "bax", "btx", "gax", "gix", "9la", "9ba", "9bt", "9ga", "9gi"};
    return b;
}
