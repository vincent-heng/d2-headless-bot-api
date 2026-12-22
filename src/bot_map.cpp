// Whole-level reads of the bot API: exits, waypoint room, preset units and the collision of a level before the player
// has walked it (declared in bot_api.h). The other reads only see the rooms loaded around the player.
// Compiled with the engine flags like bot_api.cpp. Engine sources and status: docs/API_NOTES.md, "Whole-level map".
#include <cstdint>
#include <cstring>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgCoordsStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Game/Server.h"
#include "bot_api.h"

// Engine functions declared in headers this translation unit cannot include; signatures copied from the header named.
namespace D2Common::Units {
struct D2RoomStrc* __stdcall UnitGetRoom(struct D2UnitStrc* pUnit);  // Units/Units.h:69
}
namespace D2Common::Collision {
eCollisionFlags __stdcall CheckCollisionBlockPlayerMissile(struct D2RoomStrc* pRoom, int32_t nX, int32_t nY,
                                                           eCollisionFlags eCollisionFlag);  // Collision.h:58
}
namespace D2Common::Drlg {
void __stdcall InitLevel(struct D2DrlgLevelStrc* pLevel);  // Drlg/Drlg.cpp:572
}
namespace D2Common::Drlg::DrlgRoom {
int* __fastcall GetVisArrayFromLevelId(struct D2DrlgStrc* pDrlg, eD2LevelId eLevelId);  // Drlg/DrlgRoom.h:178
}
namespace D2Common::Drlg::DrlgWarp {
int __fastcall GetWarpDestinationFromArray(struct D2DrlgLevelStrc* pLevel, uint8_t nWarpIndex);  // Drlg/DrlgWarp.h:26
}

void bot_set_status(BotStatus s);  // bot_api.cpp

namespace GS = D2Game::GAME::Server;
namespace Dun = D2Common::DUNGEON::Dungeon;

namespace {
const int kTile = 5;                // sub-tiles (engine coordinates) per tile
const int kFlagWaypoint = 0x30000;  // D2RoomExStrc::eRoomExFlags: the room holds the waypoint
const int kFlagFirstExit = 0x10;    // bit 4 + slot: the room holds the exit of that Vis slot
const int kExitSlots = 8;
const int kFnWaypoint = 23;  // Objects.txt OperateFn of the waypoints

template <class F>
int withPlayer(const char* gameName, const char* charName, F fn) {
    char name[32];
    strncpy(name, gameName, sizeof name - 1);
    name[sizeof name - 1] = 0;
    const uint32_t token = GS::QServerFindGameTokenByName(name);
    if (!token) {
        bot_set_status(BOT_NO_GAME);
        return 0;
    }
    ::SGAMEDATA* pGame = GS::QServerFindAndLockGame(token);
    if (!pGame) {
        bot_set_status(BOT_GAME_BUSY);
        return 0;
    }
    int r = 0;
    BotStatus status = BOT_NO_PLAYER;
    for (D2ClientStrc* c = pGame->pClient; c; c = c->pNext)
        if (c->pPlayer && strcmp(c->szCharName, charName) == 0) {
            r = fn(pGame, c->pPlayer);
            status = r ? BOT_OK : BOT_NO_DATA;
            break;
        }
    GS::Unlock(pGame);
    bot_set_status(status);
    return r;
}

// The level in the act the player is in, with its rooms laid out. A level known to the act but not laid out yet is laid
// out by the engine's own InitLevel, as the engine does for the far side of a warp (DrlgWarp.cpp:163).
D2DrlgLevelStrc* levelOf(D2UnitStrc* player, int levelId) {
    D2RoomStrc* r = D2Common::Units::UnitGetRoom(player);
    if (!r || !r->pRoomEx || !r->pRoomEx->pLevel || !r->pRoomEx->pLevel->pDrlg) return nullptr;
    for (D2DrlgLevelStrc* l = r->pRoomEx->pLevel->pDrlg->pLevel; l; l = l->pLevelNext) {
        if ((int)l->eD2LevelId != levelId) continue;
        if (!l->pRoomExFirst) D2Common::Drlg::InitLevel(l);
        return l->pRoomExFirst ? l : nullptr;
    }
    return nullptr;
}

void roomCentre(const D2RoomExStrc* rx, int* x, int* y) {
    *x = (rx->sCoords.WorldPosition.x * 2 + rx->sCoords.WorldSize.x) * kTile / 2;
    *y = (rx->sCoords.WorldPosition.y * 2 + rx->sCoords.WorldSize.y) * kTile / 2;
}

void copyCollision(D2RoomStrc* r, int x0, int y0, int w, int h, uint8_t* out) {
    if (!r->pCollisionGrid) return;
    const int rx = r->sCoords.dwXStart, ry = r->sCoords.dwYStart, rw = r->sCoords.dwXSize, rh = r->sCoords.dwYSize;
    for (int y = (ry > y0 ? ry : y0); y < ry + rh && y < y0 + h; y++)
        for (int x = (rx > x0 ? rx : x0); x < rx + rw && x < x0 + w; x++)
            out[(size_t)(y - y0) * w + (x - x0)] =
                D2Common::Collision::CheckCollisionBlockPlayerMissile(r, x, y, COLLIDE_BLOCK_PLAYER | COLLIDE_WALL) ? 1 : 2;
}
}  // namespace

extern "C" int bot_level_info(int levelId, BotLevelInfo* out) {
    if (!out || bot_level_act(levelId) < 0) return 0;
    const D2LevelsTxt* t = D2Common::DATATBLS::LvlTbls::LevelsGetLine((eD2LevelId)levelId);
    if (!t) return 0;
    out->waypoint = t->Waypoint == 0xFF ? -1 : t->Waypoint;
    out->monsterLevel = t->MonLvlEx[0];
    return 1;
}

extern "C" int bot_level_rect(const char* g, const char* c, int levelId, int* x, int* y, int* w, int* h) {
    if (!x || !y || !w || !h) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = levelOf(p, levelId);
        if (!l) return 0;
        *x = l->sCoordinatesAndSize.WorldPosition.x * kTile;
        *y = l->sCoordinatesAndSize.WorldPosition.y * kTile;
        *w = l->sCoordinatesAndSize.WorldSize.x * kTile;
        *h = l->sCoordinatesAndSize.WorldSize.y * kTile;
        return 1;
    });
}

// A room without a D2RoomStrc is built, copied and freed at once. FreeIdleRooms (Server.cpp:1057) frees the rooms nobody
// is near in the same way; doing it here, before the frame's sInitNewRooms (Server.cpp:1013), keeps the room unpopulated,
// so its monsters appear as usual when the player comes near it for real.
extern "C" int bot_level_map(const char* g, const char* c, int levelId, int x0, int y0, int w, int h, uint8_t* out) {
    if (!out || w <= 0 || h <= 0) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = levelOf(p, levelId);
        if (!l) return 0;
        memset(out, 0, (size_t)w * (size_t)h);
        for (D2RoomExStrc* rx = l->pRoomExFirst; rx; rx = rx->pRoomExNext) {
            if (rx->pRoom) {
                copyCollision(rx->pRoom, x0, y0, w, h, out);
                continue;
            }
            D2RoomStrc* r = Dun::InitRoomEx(rx);
            if (!r) continue;
            copyCollision(r, x0, y0, w, h, out);
            if (!r->pUnitList && r->pDrlgAct && Dun::DrlgRoomTestRoomCanUntile(r->pDrlgAct, r))
                Dun::DrlgRoomRemoveRoomFromAct(r->pDrlgAct, r);
        }
        return 1;
    });
}

extern "C" int bot_level_exits(const char* g, const char* c, int levelId, BotLevelExit* out, int cap) {
    if (cap < 0 || (cap > 0 && !out)) return -1;
    int n = -1;
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2DrlgLevelStrc* l = levelOf(p, levelId);
        if (!l) return 0;
        const int* vis = D2Common::Drlg::DrlgRoom::GetVisArrayFromLevelId(l->pDrlg, (eD2LevelId)levelId);
        n = 0;
        for (int slot = 0; vis && slot < kExitSlots; slot++) {
            if (vis[slot] <= 0) continue;
            for (const D2RoomExStrc* rx = l->pRoomExFirst; rx && n < cap; rx = rx->pRoomExNext) {
                if (!(rx->eRoomExFlags & (kFlagFirstExit << slot))) continue;
                BotLevelExit e = {};
                e.toLevel = vis[slot];
                e.warpClass = D2Common::Drlg::DrlgWarp::GetWarpDestinationFromArray(l, (uint8_t)slot);  // a LvlWarp.txt id
                e.hasWarp = e.warpClass != -1;
                roomCentre(rx, &e.x, &e.y);
                bool exact = false;  // a room can hold two stairs (the Forgotten Tower): the one of this slot wins
                for (const D2PresetUnitStrc* u = rx->pPresetUnit; u && !exact; u = u->pPresetUnitNext)
                    if (u->eType == BOT_UNIT_WARP) {
                        e.x = rx->sCoords.WorldPosition.x * kTile + u->nPosX;
                        e.y = rx->sCoords.WorldPosition.y * kTile + u->nPosY;
                        exact = u->nClassId == e.warpClass;
                    }
                out[n++] = e;
                if (!e.hasWarp) break;  // a border flags most rooms of the level: once is enough, or they fill the list
            }
        }
        return 1;
    });
    return n;
}

extern "C" int bot_level_waypoint(const char* g, const char* c, int levelId, int* x, int* y) {
    if (!x || !y) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = levelOf(p, levelId);
        for (const D2RoomExStrc* rx = l ? l->pRoomExFirst : nullptr; rx; rx = rx->pRoomExNext) {
            if (!(rx->eRoomExFlags & kFlagWaypoint)) continue;
            roomCentre(rx, x, y);
            for (const D2PresetUnitStrc* u = rx->pPresetUnit; u; u = u->pPresetUnitNext)
                if (u->eType == BOT_UNIT_OBJECT && bot_object_is_waypoint(u->nClassId)) {
                    *x = rx->sCoords.WorldPosition.x * kTile + u->nPosX;
                    *y = rx->sCoords.WorldPosition.y * kTile + u->nPosY;
                }
            return 1;
        }
        return 0;
    });
}

extern "C" int bot_level_presets(const char* g, const char* c, int levelId, BotPreset* out, int cap) {
    if (cap < 0 || (cap > 0 && !out)) return -1;
    int n = -1;
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = levelOf(p, levelId);
        if (!l) return 0;
        n = 0;
        // Read the list directly: GetPresetUnits (DrlgRoom.cpp:1065) marks the units as taken, and they would not spawn.
        for (const D2RoomExStrc* rx = l->pRoomExFirst; rx; rx = rx->pRoomExNext)
            for (const D2PresetUnitStrc* u = rx->pPresetUnit; u && n < cap; u = u->pPresetUnitNext)
                out[n++] = BotPreset{(int)u->eType, u->nClassId, rx->sCoords.WorldPosition.x * kTile + u->nPosX,
                                     rx->sCoords.WorldPosition.y * kTile + u->nPosY};
        return 1;
    });
    return n;
}

extern "C" int bot_staff_tomb(const char* g, const char* c) {
    int level = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        if (!pGame->pAct[1]) return 0;
        level = (int)Dun::GetHoradricStaffTombLevelId(pGame->pAct[1]);
        return 1;
    });
    return level;
}

extern "C" int bot_object_is_waypoint(int classId) {
    if (classId < 0 || classId >= BOT_OBJECT_CLASSES) return 0;
    const D2ObjectsTxt* t = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(classId);
    return t && t->OperateFn == kFnWaypoint;
}

extern "C" int bot_object_is_door(int classId) {
    if (classId < 0 || classId >= BOT_OBJECT_CLASSES) return 0;
    const D2ObjectsTxt* t = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(classId);
    return t && t->IsDoor;
}
