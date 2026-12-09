// Names of the BotStatus values. A pure function: no engine access.
#include "bot_api.h"

extern "C" const char* bot_status_name(BotStatus s) {
    switch (s) {
    case BOT_OK: return "ok";
    case BOT_NO_GAME: return "no game";
    case BOT_GAME_BUSY: return "game busy";
    case BOT_NO_PLAYER: return "no player";
    case BOT_NO_DATA: return "no data";
    }
    return "?";
}
