// Paladin: a bot that plays Normal difficulty from level 1 to Baal.
//
// Zeal with an aura: the aura stays on the right button, so every attack of this class goes out with the left one.
// Vengeance adds fire, lightning and cold for the monsters that weapons do not hurt.
#include "builds.h"

ClassBuild paladinBuild() {
    ClassBuild b;
    b.name = "Paladin";
    enum {
        Sacrifice = 96,
        Might = 98,
        HolyFire = 102,
        Zeal = 106,
        BlessedAim = 108,
        Vengeance = 111,
        Concentration = 113,
        Fanaticism = 122
    };
    b.stats = {{STR, 35}, {VIT, 45}, {DEX, 35}, {STR, 55}, {VIT, 90}, {DEX, 50}, {STR, 75}, {VIT, 300}};
    b.skills = {{Sacrifice, 1},     {Might, 3},     {HolyFire, 1},    {Zeal, 4},  {BlessedAim, 1}, {Vengeance, 1},
                {Concentration, 6}, {Vengeance, 4}, {Fanaticism, 20}, {Zeal, 10}, {Sacrifice, 20}};
    b.attacks = {{Zeal, PHYSICAL, 3, 2, false, 0, 0, true},
                 {Vengeance, FIRE | LIGHTNING | COLD, 3, 6, false, 0, 0, true},
                 {Sacrifice, PHYSICAL, 3, 0, false, 0, 0, true}};
    b.buffs = {{Fanaticism, 0, 0}, {Concentration, 0, 0}, {Might, 0, 0}};
    return b;
}
