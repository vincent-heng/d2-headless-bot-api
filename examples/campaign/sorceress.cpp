// Sorceress: a bot that plays Normal difficulty from level 1 to Baal.
//
// Fire: Fire Bolt, then Fire Ball with its mastery, and Ice Blast for what fire does not hurt. Static Field takes the life
// of the bosses down, and Teleport crosses the levels from 18 on.
#include "builds.h"

ClassBuild sorceressBuild() {
    ClassBuild b;
    b.name = "Sorceress";
    enum {
        FireBolt = 36,
        Warmth = 37,
        IceBolt = 39,
        FrozenArmor = 40,
        StaticField = 42,
        Telekinesis = 43,
        IceBlast = 45,
        FireBall = 47,
        Teleport = 54,
        FireMastery = 61
    };
    b.stats = {{VIT, 25}, {ENE, 45}, {STR, 25}, {VIT, 60}, {ENE, 70}, {STR, 45}, {VIT, 110}, {ENE, 110}, {VIT, 300}};
    b.skills = {{FireBolt, 4},    {Warmth, 1},   {FrozenArmor, 1}, {IceBolt, 1},      {StaticField, 1},
                {Telekinesis, 1}, {IceBlast, 1}, {FireBall, 6},    {Teleport, 1},     {FireBall, 12},
                {FireMastery, 4}, {IceBlast, 4}, {FireBall, 20},   {FireMastery, 20}, {FireBolt, 20}};
    b.attacks = {{StaticField, LIGHTNING, 5, 9, true, 2, 10, false, true},
                 {FireBall, FIRE, 18, 6},
                 {FireBolt, FIRE, 18, 3},
                 {IceBlast, COLD, 18, 7},
                 {IceBolt, COLD, 18, 3}};
    b.buffs = {{FrozenArmor, 110, 7}};
    b.teleport = b.caster = true;
    b.manaPotions = 8;
    return b;
}
