// Assassin: a bot that plays Normal difficulty from level 1 to Baal.
//
// Traps: up to five sentries that shoot on their own while the Assassin keeps her distance and throws Fire Blasts.
#include "builds.h"

ClassBuild assassinBuild() {
    ClassBuild b;
    b.name = "Assassin";
    enum {
        FireBlast = 251,
        ClawMastery = 252,
        ShockWeb = 256,
        BurstOfSpeed = 258,
        ChargedBoltSentry = 261,
        WakeOfFire = 262,
        Fade = 267,
        LightningSentry = 271,
        DeathSentry = 276
    };
    b.stats = {{VIT, 35}, {ENE, 35}, {STR, 30}, {VIT, 65}, {ENE, 50}, {STR, 50}, {DEX, 35}, {VIT, 110}, {ENE, 120}, {VIT, 300}};
    b.skills = {{FireBlast, 5}, {ShockWeb, 1},         {ClawMastery, 1}, {BurstOfSpeed, 1},     {WakeOfFire, 8},  {ChargedBoltSentry, 1},
                {Fade, 1},      {LightningSentry, 10}, {DeathSentry, 1}, {LightningSentry, 20}, {WakeOfFire, 20}, {FireBlast, 20}};
    b.attacks = {{LightningSentry, LIGHTNING, 14, 20, true, 3, 10, false, false, true},
                 {WakeOfFire, FIRE, 12, 13, true, 2, 10, false, false, true},
                 {DeathSentry, LIGHTNING, 14, 20, true, 1, 20},
                 {FireBlast, FIRE, 14, 3},
                 {ShockWeb, LIGHTNING, 14, 6, true, 2, 4}};
    b.buffs = {{Fade, 100, 10}, {BurstOfSpeed, 100, 10}};
    b.caster = true;
    b.manaPotions = 8;
    return b;
}
