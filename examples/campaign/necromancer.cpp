// Necromancer: a bot that plays Normal difficulty from level 1 to Baal.
//
// Bone: Teeth, then Bone Spear and Bone Spirit, which almost nothing resists, behind a golem and a few skeletons.
#include "builds.h"

ClassBuild necromancerBuild() {
    ClassBuild b;
    b.name = "Necromancer";
    enum {
        AmplifyDamage = 66,
        Teeth = 67,
        BoneArmor = 68,
        SkeletonMastery = 69,
        RaiseSkeleton = 70,
        CorpseExplosion = 74,
        ClayGolem = 75,
        BoneSpear = 84,
        BoneSpirit = 93
    };
    b.stats = {{VIT, 25}, {ENE, 40}, {STR, 25}, {VIT, 60}, {ENE, 65}, {STR, 45}, {VIT, 110}, {ENE, 110}, {VIT, 300}};
    b.skills = {{RaiseSkeleton, 2},   {Teeth, 4},         {AmplifyDamage, 1},   {BoneArmor, 1},  {ClayGolem, 1},
                {CorpseExplosion, 1}, {RaiseSkeleton, 3}, {SkeletonMastery, 1}, {BoneSpear, 13}, {BoneSpirit, 5},
                {BoneSpear, 20},      {Teeth, 20},        {BoneSpirit, 20}};
    b.attacks = {{BoneSpirit, MAGIC, 18, 12}, {BoneSpear, MAGIC, 16, 8}, {Teeth, MAGIC, 14, 5}};
    b.buffs = {{BoneArmor, 90, 11}, {ClayGolem, 60, 15}};
    b.curse = AmplifyDamage;
    b.raiseSkeleton = RaiseSkeleton;
    b.skeletons = 3;
    b.caster = true;
    b.manaPotions = 8;
    return b;
}
