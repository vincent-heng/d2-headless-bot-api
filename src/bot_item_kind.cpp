// bot_item_kind (see bot_api.h): kind and tier of an item code. No engine access, so it builds with any
// C++17 compiler and is covered by tests/unit_tests.cpp. Codes are Misc.txt codes.
#include <cstring>

#include "bot_api.h"

extern "C" int bot_item_kind(const char* c, int* tier) {
    int kind = BIK_OTHER, t = 0;
    if (c) {
        const bool potionDigit = c[0] && c[1] && c[2] >= '1' && c[2] <= '5' && !c[3];
        if (c[0] == 'h' && c[1] == 'p' && potionDigit) { kind = BIK_HEALTH; t = c[2] - '0'; }
        else if (c[0] == 'm' && c[1] == 'p' && potionDigit) { kind = BIK_MANA; t = c[2] - '0'; }
        else if (!strcmp(c, "rvs")) { kind = BIK_REJUV; t = 1; }
        else if (!strcmp(c, "rvl")) { kind = BIK_REJUV; t = 2; }
        else if (!strcmp(c, "tsc")) kind = BIK_TP_SCROLL;
        else if (!strcmp(c, "isc")) kind = BIK_ID_SCROLL;
        else if (!strcmp(c, "tbk")) kind = BIK_TP_TOME;
        else if (!strcmp(c, "ibk")) kind = BIK_ID_TOME;
        else if (!strcmp(c, "lbl") || !strcmp(c, "vbl") || !strcmp(c, "mbl") || !strcmp(c, "tbl") || !strcmp(c, "hbl")) kind = BIK_BELT;
    }
    if (tier) *tier = t;
    return kind;
}
