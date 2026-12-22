// Necromancer: a bot that plays Normal difficulty from level 1 to Baal.
//
// An army: skeletons and a clay golem hold the monsters, cursed by Amplify Damage, while Teeth and Bone Spear come from behind.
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
        BoneSpear = 84
    };
    b.stats = {{VIT, 25}, {ENE, 40}, {STR, 25}, {VIT, 60}, {ENE, 65}, {STR, 45}, {VIT, 110}, {ENE, 110}, {VIT, 300}};
    b.skills = {{RaiseSkeleton, 3},  {Teeth, 3},     {AmplifyDamage, 1},    {BoneArmor, 1},      {SkeletonMastery, 3}, {ClayGolem, 1},
                {RaiseSkeleton, 9},  {CorpseExplosion, 1}, {BoneSpear, 4},  {SkeletonMastery, 6}, {RaiseSkeleton, 20},
                {SkeletonMastery, 20}, {BoneSpear, 20}};
    b.attacks = {{BoneSpear, MAGIC, 16, 8}, {Teeth, MAGIC, 14, 5}};
    b.buffs = {{BoneArmor, 90, 11}, {ClayGolem, 60, 15}};
    b.curse = AmplifyDamage;
    b.raiseSkeleton = RaiseSkeleton;
    b.skeletons = 3;
    b.caster = true;
    b.manaPotions = 8;
    return b;
}
