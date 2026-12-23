// Druid: a bot that plays Normal difficulty from level 1 to Baal.
//
// Fire of the elements: Firestorm, then Fissure and Volcano under the monsters while wolves and a spirit hold them there.
#include "builds.h"

ClassBuild druidBuild() {
    ClassBuild b;
    b.name = "Druid";
    enum {
        Raven = 221,
        Firestorm = 225,
        OakSage = 226,
        SpiritWolf = 227,
        MoltenBoulder = 229,
        Fissure = 234,
        DireWolf = 237,
        Volcano = 244,
        Grizzly = 247
    };
    b.stats = {{VIT, 35}, {ENE, 35}, {STR, 30}, {VIT, 65}, {ENE, 55}, {STR, 50}, {VIT, 300}};
    b.skills = {{Firestorm, 4}, {Raven, 1},   {SpiritWolf, 1}, {OakSage, 1}, {MoltenBoulder, 1}, {Fissure, 8},  {DireWolf, 1},
                {OakSage, 3},   {Volcano, 4},    {Grizzly, 1}, {Fissure, 20},      {Volcano, 20}, {Firestorm, 20}};
    b.attacks = {{Volcano, PHYSICAL | FIRE, 14, 25, true, 1, 5},
                 {Fissure, FIRE, 14, 15, true, 1, 2},
                 {Firestorm, FIRE, 8, 4},
                 {MoltenBoulder, PHYSICAL | FIRE, 10, 10, false, 1, 2}};
    b.buffs = {{Grizzly, 90, 40}, {DireWolf, 90, 20}, {SpiritWolf, 60, 15}, {OakSage, 90, 15}};
    b.caster = true;
    b.manaPotions = 8;
    return b;
}
