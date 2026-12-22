// Amazon: a bot that plays Normal difficulty from level 1 to Baal.
//
// Javelins and spears in hand: Jab first, then Power Strike and Charged Strike, whose bolts clear everything around a big
// monster. Dodge, Avoid and Evade make a melee Amazon survive, and the Valkyrie takes the blows from level 30 on.
#include "builds.h"

ClassBuild amazonBuild() {
    ClassBuild b;
    b.name = "Amazon";
    enum {
        InnerSight = 8,
        CriticalStrike = 9,
        Jab = 10,
        Dodge = 13,
        PowerStrike = 14,
        PoisonJavelin = 15,
        SlowMissiles = 17,
        Avoid = 18,
        LightningBolt = 20,
        Penetrate = 23,
        ChargedStrike = 24,
        Decoy = 28,
        Evade = 29,
        Valkyrie = 32
    };
    b.stats = {{STR, 35}, {DEX, 45}, {VIT, 45}, {STR, 50}, {DEX, 65}, {VIT, 80}, {ENE, 25}, {STR, 65}, {VIT, 300}};
    b.skills = {{Jab, 3},           {PowerStrike, 1}, {Dodge, 1},          {CriticalStrike, 1}, {InnerSight, 1}, {PoisonJavelin, 1},
                {LightningBolt, 1}, {Avoid, 1},       {SlowMissiles, 1},   {ChargedStrike, 8},  {Penetrate, 1},  {Decoy, 1},
                {Evade, 1},         {Valkyrie, 3},    {ChargedStrike, 20}, {PowerStrike, 6}};
    b.attacks = {{ChargedStrike, PHYSICAL | LIGHTNING, 3, 6}, {PowerStrike, PHYSICAL | LIGHTNING, 3, 3}, {Jab, PHYSICAL, 3, 3}};
    b.buffs = {{Valkyrie, 120, 30}};
    b.weapons = {"jav", "pil", "ssp", "glv", "tsp", "am5", "spr", "tri", "brn", "spt", "pik", "am4", "9ja", "9pi", "9s9", "9gl", "9ts", "ama"};
    return b;
}
