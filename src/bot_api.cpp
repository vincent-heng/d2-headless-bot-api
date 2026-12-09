// Bot API implementation. Compiled with the engine's flags (build.sh), like posread.cpp.
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Game/Monster/Create.h"
#include "Source/D2Common/Stats/StatsEx.h"

#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/D2DrlgCoordsStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Collision.h"
#include "bot_api.h"

namespace D2Common::Units {
void __stdcall GetCoords(struct D2UnitStrc* pUnit, POINT* pPoint);
struct D2RoomStrc* __stdcall UNITS_GetRoom(struct D2UnitStrc* pUnit);
}
namespace GS = D2Game::GAME::Server;

namespace {
// Locks the game, finds the player's unit, runs fn(game, unit), unlocks.
template <class F> int withPlayer(const char* gameName, const char* charName, F fn) {
    char name[32];
    strncpy(name, gameName, sizeof name - 1);
    name[sizeof name - 1] = 0;
    const uint32_t token = GS::QSERVER_FindGameTokenByName(name);
    if (!token) return 0;
    ::SGAMEDATA* pGame = GS::QSERVER_FindAndLockGame(token);
    if (!pGame) return 0;
    int r = 0;
    for (D2ClientStrc* c = pGame->pClient; c; c = c->pNext)
        if (c->pPlayer && strcmp(c->szCharName, charName) == 0) { r = fn(pGame, c->pPlayer); break; }
    GS::Unlock(pGame);
    return r;
}
int stat(D2UnitStrc* u, uint32_t s) { return D2Common::Stats::StatsEx::SERVER_GetUnitStat(u, s, 0); }
}  // namespace

extern "C" void bot_dump_g0(const char* g, const char* c);
static int bot_self_read(const char* g, const char* c, BotSelf* o);
// RD_G0DUMP=1 prints every G0 read once, after the first successful bot_self (verification aid).
extern "C" int bot_self(const char* g, const char* c, BotSelf* o) {
    static bool dumped = false;
    const int r = bot_self_read(g, c, o);
    if (r && !dumped && getenv("RD_G0DUMP")) { dumped = true; bot_dump_g0(g, c); }
    return r;
}
static int bot_self_read(const char* g, const char* c, BotSelf* o) {
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        tagPOINT pt = {};
        D2Common::Units::GetCoords(p, &pt);
        o->uid = p->nUnitGUID; o->x = pt.x; o->y = pt.y;
        o->life = stat(p, 6) >> 8; o->maxlife = stat(p, 7) >> 8;   // UNITSTAT_hitpoints=6, maxhp=7
        if (getenv("RD_VERBOSE")) fprintf(stderr, "[api] raw str=%d vit=%d hp=%d maxhp=%d mana=%d\n", stat(p,0), stat(p,3), stat(p,6), stat(p,7), stat(p,8));
        o->level = stat(p, 12); o->xp = (uint32_t)stat(p, 13);      // UNITSTAT_level=12, experience=13
        return 1;
    });
}

extern "C" int bot_monsters(const char* g, const char* c, int maxDist, BotMonster* out, int cap) {
    int n = 0;
    int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        tagPOINT me = {};
        D2Common::Units::GetCoords(p, &me);
        D2RoomStrc* room = D2Common::Units::UNITS_GetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 1) continue;  // 1 = monster
                tagPOINT pt = {};
                D2Common::Units::GetCoords(u, &pt);
                const int dx = pt.x - me.x, dy = pt.y - me.y;
                if (dx * dx + dy * dy > maxDist * maxDist || n >= cap) continue;
                out[n++] = BotMonster{u->nUnitGUID, u->nClassId, pt.x, pt.y, stat(u, 6) >> 8, stat(u, 6), (int)u->eAnimMode.eMonsterMode, stat(u, 7) >> 8};
            }
        }
        return 1;
    });
    return ok ? n : -1;
}

extern "C" uint32_t bot_spawn_monster(const char* g, const char* c, int classId, int dx, int dy) {
    uint32_t guid = 0;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        tagPOINT pt = {};
        D2Common::Units::GetCoords(p, &pt);
        D2RoomStrc* room = D2Common::Units::UNITS_GetRoom(p);
        if (!room) return 0;
        D2UnitStrc* m = D2Game::Monster::Create::SpawnMonsterAtRoomPos(pGame, room, pt.x + dx, pt.y + dy, (uint32_t)classId, 1 /* Neutral, see notes */, 8, 0);
        if (m && (uintptr_t)m > 0x1000) guid = m->nUnitGUID;
        return 1;
    });
    return guid;
}

// Level id of the player's room (D2Common::DUNGEON::Dungeon::DRLGROOM_GetLevelIdFromRoom, Dungeon.h:101).
extern "C" int bot_level_id(const char* g, const char* c) {
    int id = -1;
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UNITS_GetRoom(p);
        if (r) id = (int)D2Common::DUNGEON::Dungeon::DRLGROOM_GetLevelIdFromRoom(r);
        return 1;
    });
    return id;
}

// Skills.txt "town" column: D2SkillsTxt::InTown (D2Common.h:7389), 1 = usable in town. -1 if the id is invalid.
extern "C" int bot_skill_town(int skill) {
    auto* t = D2Common::ITEMS::Items::sgptDataTable;
    if (skill < 0 || skill >= t->nTxtSkillsCount) return -1;
    return t->pTxtSkills[skill].InTown;
}

// Debug: prints the player's level, its rectangle and warp points, then the levels chained to it.
extern "C" void bot_dump_levels(const char* g, const char* c) {
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UNITS_GetRoom(p);
        if (!r || !r->pRoomEx || !r->pRoomEx->pLevel) return 0;
        D2DrlgLevelStrc* me = r->pRoomEx->pLevel;
        for (D2DrlgLevelStrc* l = me; l; l = l->pLevelNext) {
            fprintf(stderr, "[levels] id=%d pos=(%d,%d) size=(%d,%d) warps=%d", l->eD2LevelId, l->sCoordinatesAndSize.WorldPosition.x, l->sCoordinatesAndSize.WorldPosition.y,
                    l->sCoordinatesAndSize.WorldSize.x, l->sCoordinatesAndSize.WorldSize.y, l->sWarpCoordinates.nEntriesCount);
            for (int i = 0; i < l->sWarpCoordinates.nEntriesCount && i < 9; i++) fprintf(stderr, " (%d,%d)", l->sWarpCoordinates.anX[i], l->sWarpCoordinates.anY[i]);
            fputc('\n', stderr);
        }
        return 1;
    });
}

// Position data of a level in the player's coordinates (tile * 5, as GetCoords). which: 0 = centre of the level,
// 1 = its first warp point. Level chain: D2DrlgLevelStrc::pLevelNext (0x1AC), rect at 0x1C, warps at 0x1E0
// (Drlg/D2DrlgLevelStrc.h:69,79,83). Returns 1 when found.
extern "C" int bot_level_point(const char* g, const char* c, int levelId, int which, int* x, int* y) {
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UNITS_GetRoom(p);
        if (!r || !r->pRoomEx || !r->pRoomEx->pLevel) return 0;
        for (D2DrlgLevelStrc* l = r->pRoomEx->pLevel; l; l = l->pLevelNext) {
            if (l->eD2LevelId != levelId) continue;
            if (which == 0) {
                *x = (l->sCoordinatesAndSize.WorldPosition.x + l->sCoordinatesAndSize.WorldSize.x / 2) * 5;
                *y = (l->sCoordinatesAndSize.WorldPosition.y + l->sCoordinatesAndSize.WorldSize.y / 2) * 5;
                return 1;
            }
            if (which >= 2 && which <= 5) {  // corners of the level rectangle, inset by 8 tiles
                const int k = which - 2, ins = 8;
                const int rx = l->sCoordinatesAndSize.WorldPosition.x, ry = l->sCoordinatesAndSize.WorldPosition.y;
                const int rw = l->sCoordinatesAndSize.WorldSize.x, rh = l->sCoordinatesAndSize.WorldSize.y;
                *x = ((k & 1) ? rx + rw - ins : rx + ins) * 5;
                *y = ((k & 2) ? ry + rh - ins : ry + ins) * 5;
                return 1;
            }
            if (l->sWarpCoordinates.nEntriesCount < 1) return 0;
            *x = l->sWarpCoordinates.anX[0]; *y = l->sWarpCoordinates.anY[0];
            return 1;
        }
        return 0;
    });
}

// Every warp point of a level: sWarpCoordinates.nEntriesCount entries, anX/anY[0..n-1] (same source and units as bot_level_point which = 1).
extern "C" int bot_level_warps(const char* g, const char* c, int levelId, int* xs, int* ys, int cap) {
    int n = -1;
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UNITS_GetRoom(p);
        if (!r || !r->pRoomEx || !r->pRoomEx->pLevel) return 0;
        for (D2DrlgLevelStrc* l = r->pRoomEx->pLevel; l; l = l->pLevelNext) {
            if (l->eD2LevelId != levelId) continue;
            n = l->sWarpCoordinates.nEntriesCount;
            for (int i = 0; i < n && i < cap; i++) { xs[i] = l->sWarpCoordinates.anX[i]; ys[i] = l->sWarpCoordinates.anY[i]; }
            return 1;
        }
        return 0;
    });
    return n;
}

// Collision grid around the player, in subtile coordinates. For each cell (x0+i, y0+j):
// 0 = no active room covers it (unknown), 1 = blocked for a player, 2 = free.
// Room bounds: D2RoomStrc::sCoords (D2Common/D2RoomStrc.h:59 area, D2DrlgRoomCoordsStrc.h:20-24);
// per-cell test: D2Common::Collision CheckCollision_BlockPlayerMissile (Collision.h:58) with COLLIDE_BLOCK_PLAYER|COLLIDE_WALL.
namespace D2Common::Collision { eCollisionFlags __stdcall CheckCollision_BlockPlayerMissile(struct D2RoomStrc* pRoom, int32_t nX, int32_t nY, eCollisionFlags eCollisionFlag); }
extern "C" int bot_collision(const char* g, const char* c, int x0, int y0, int w, int h, uint8_t* out) {
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UNITS_GetRoom(p);
        if (!room) return 0;
        memset(out, 0, (size_t)w * h);
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            if (!r || !r->pCollisionGrid) continue;
            const int rx = r->sCoords.dwXStart, ry = r->sCoords.dwYStart, rw = r->sCoords.dwXSize, rh = r->sCoords.dwYSize;
            for (int y = (ry > y0 ? ry : y0); y < ry + rh && y < y0 + h; y++)
                for (int x = (rx > x0 ? rx : x0); x < rx + rw && x < x0 + w; x++) {
                    const eCollisionFlags f = D2Common::Collision::CheckCollision_BlockPlayerMissile(r, x, y, COLLIDE_BLOCK_PLAYER | COLLIDE_WALL);
                    out[(y - y0) * w + (x - x0)] = f ? 1 : 2;
                }
        }
        return 1;
    });
}

extern "C" void bot_set_seed(uint32_t seed) { GS::GAME_SetForcedGameSeed(seed); }
extern "C" int bot_game_seed(const char* g, uint32_t* low, uint32_t* high) {
    char name[32]; strncpy(name, g, sizeof name - 1); name[sizeof name - 1] = 0;
    const uint32_t token = GS::QSERVER_FindGameTokenByName(name);
    if (!token) return 0;
    ::SGAMEDATA* pGame = GS::QSERVER_FindAndLockGame(token);
    if (!pGame) return 0;
    *low = pGame->pInitSeed.nSeedLow; *high = pGame->pInitSeed.nSeedHigh;
    GS::Unlock(pGame);
    return 1;
}

// MonStats.txt HP range of a class, Normal difficulty (D2MonStatsTxt::aMinHP/aMaxHP, D2MonStatsTxt.h:126-127),
// record array sgptDataTable->pTxtMonStats (D2Common.h:643).
#include "Source/D2Common/D2MonStatsTxt.h"
extern "C" int bot_monster_hp_range(int classId, int* lo, int* hi) {
    auto* t = D2Common::ITEMS::Items::sgptDataTable;
    if (classId < 0 || !t->pTxtMonStats) return 0;
    D2MonStatsTxt* m = t->pTxtMonStats + classId;
    *lo = m->aMinHP[0]; *hi = m->aMaxHP[0];
    return 1;
}

// ---------------------------------------------------------------------------------------------
// G0 extensions. Struct and stat citations are in API_NOTES.md (section "G0 reads").
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/Unit.h"

namespace D2Common::INVENTORY::Inventory { struct D2UnitStrc* __stdcall INVENTORY_GetNextItem(struct D2UnitStrc* pUnit); struct D2UnitStrc* __stdcall INVENTORY_GetFirstItem(struct D2InventoryStrc* pInventory); }
namespace D2Common::ITEMS::Items { uint32_t __stdcall ITEM_GetItemsTxt_szCode(struct D2UnitStrc* pUnit); }
namespace D2Common::Stats::StatsEx { int __stdcall STATLIST_GetBaseStatValue(struct D2StatListExStrc* pStatList, eD2UnitStat eUnitStat, uint32_t nLayer); }

namespace {
// Static path of an item: D2UnitStrc::pPath.pStaticPath -> D2StaticPathStrc {pRoom, nScreenX, nScreenY, nPosX, nPosY}
// (D2Common.h:7680-7685; local mirror because D2Common.h cannot be included here; pointers are 8 bytes on this build).
struct StaticPathMirror { void* pRoom; int nScreenX, nScreenY, nPosX, nPosY; };
void itemCell(D2UnitStrc* it, int* x, int* y) {
    const StaticPathMirror* sp = (const StaticPathMirror*)it->pPath.pStaticPath;
    *x = sp ? sp->nPosX : 0;
    *y = sp ? sp->nPosY : 0;
}
int durPct(D2UnitStrc* it) {
    const int mx = stat(it, 73), cur = stat(it, 72);  // maxdurability 73, durability 72 (d2_enums.h:14659-14660)
    return mx > 0 ? cur * 100 / mx : -1;
}
void classify(const char* c, int* kind, int* tier) {
    *kind = BIK_OTHER; *tier = 0;
    if (c[0] == 'h' && c[1] == 'p' && c[2] >= '1' && c[2] <= '5') { *kind = BIK_HEALTH; *tier = c[2] - '0'; }
    else if (c[0] == 'm' && c[1] == 'p' && c[2] >= '1' && c[2] <= '5') { *kind = BIK_MANA; *tier = c[2] - '0'; }
    else if (!strcmp(c, "rvs")) { *kind = BIK_REJUV; *tier = 1; }
    else if (!strcmp(c, "rvl")) { *kind = BIK_REJUV; *tier = 2; }
    else if (!strcmp(c, "tsc")) *kind = BIK_TP_SCROLL;
    else if (!strcmp(c, "isc")) *kind = BIK_ID_SCROLL;
    else if (!strcmp(c, "tbk")) *kind = BIK_TP_TOME;
    else if (!strcmp(c, "ibk")) *kind = BIK_ID_TOME;
    else if (!strcmp(c, "lbl") || !strcmp(c, "vbl") || !strcmp(c, "mbl") || !strcmp(c, "tbl") || !strcmp(c, "hbl")) *kind = BIK_BELT;
}
// Support caster (shaman) class ids from d2_enums.h:3895-3899, 4084-4085, 4398-4400. Blood Raven id is not in the enum, see API_NOTES.md.
bool isSupportCaster(int id) {
    switch (id) { case 58: case 59: case 60: case 61: case 62: case 278: case 279: case 645: case 646: case 647: return true; }
    return false;
}
}  // namespace

extern "C" int bot_stats(const char* g, const char* c, BotStats* o) {
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        o->mana = stat(p, 8) >> 8; o->maxmana = stat(p, 9) >> 8;          // mana 8, maxmana 9
        o->gold = stat(p, 14); o->goldBank = stat(p, 15);                // gold 14, goldbank 15
        o->statPoints = stat(p, 4); o->skillPoints = stat(p, 5);         // statpts 4, newskills 5
        auto base = [&](int s) { return D2Common::Stats::StatsEx::STATLIST_GetBaseStatValue(p->pStatsEx, s, 0); };
        o->str = base(0); o->ene = base(1); o->dex = base(2); o->vit = base(3);
        o->minDurPct = 100;
        for (D2UnitStrc* it = p->pInventory ? D2Common::INVENTORY::Inventory::INVENTORY_GetFirstItem(p->pInventory) : nullptr; it; it = D2Common::INVENTORY::Inventory::INVENTORY_GetNextItem(it)) {
            if (it->eAnimMode.eItemMode != 1) continue;  // equipped
            const int d = durPct(it);
            if (d >= 0 && d < o->minDurPct) o->minDurPct = d;
        }
        return 1;
    });
}

extern "C" int bot_items(const char* g, const char* c, BotItem* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        for (D2UnitStrc* it = p->pInventory ? D2Common::INVENTORY::Inventory::INVENTORY_GetFirstItem(p->pInventory) : nullptr; it && n < cap; it = D2Common::INVENTORY::Inventory::INVENTORY_GetNextItem(it)) {
            BotItem& b = out[n++];
            memset(&b, 0, sizeof b);
            b.id = it->nUnitGUID;
            const uint32_t code = D2Common::ITEMS::Items::ITEM_GetItemsTxt_szCode(it);
            memcpy(b.code, &code, 4);
            for (int i = 3; i >= 0 && b.code[i] == ' '; i--) b.code[i] = 0;
            classify(b.code, &b.kind, &b.tier);
            const uint32_t m = it->eAnimMode.eItemMode;
            b.loc = m == 0 ? BIL_INVENTORY : m == 1 ? BIL_EQUIPPED : m == 2 ? BIL_BELT : BIL_OTHER;
            itemCell(it, &b.x, &b.y);
            if (m == 1 && it->pUnitData.pUnitDataItem) b.bodyLoc = (int)it->pUnitData.pUnitDataItem->eBodyLoc;
            b.qty = stat(it, 70); if (b.qty < 1) b.qty = 1;               // quantity 70
            b.durPct = durPct(it);
        }
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_skills(const char* g, const char* c, BotSkill* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        for (D2SkillStrc* s = p->pSkillsList ? p->pSkillsList->pFirstSkill : nullptr; s && n < cap; s = s->pNext)
            if (s->pRecord) out[n++] = BotSkill{s->pRecord->skill, s->nLevel, D2Common::Skills::GetSkillBonus(p, (eD2Skills)s->pRecord->skill)};   // effective bonus: items (item_singleskill etc.), shrines, all-skills
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_monster_info(const char* g, const char* c, uint32_t guid, BotMonsterInfo* o) {
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UNITS_GetRoom(p);
        if (!room) return 0;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 1 || u->nUnitGUID != guid || !u->pUnitData.pUnitDataMonster) continue;
                D2UnitDataMonsterStrc* md = u->pUnitData.pUnitDataMonster;
                D2MonStatsTxt* t = md->pMonStatsTxt;
                memset(o, 0, sizeof *o);
                o->classId = u->nClassId;
                o->alignment = t ? t->Align : 0;
                o->level = stat(u, 12);
                o->unique = (md->eMonsterType & (0x02 | 0x08)) != 0;
                o->special = (md->eMonsterType & (0x02 | 0x04 | 0x08)) != 0;   // 0x04 champion: from memory, not in the struct comment
                o->supportCaster = isSupportCaster(u->nClassId);
                if (t) { o->neverCount = t->neverCount; o->flying = t->flying; o->npc = t->npc; }
                o->physImmune = stat(u, 36) >= 100;                              // damageresist 36
                return 1;
            }
        }
        return 0;
    });
}

extern "C" void bot_dump_g0(const char* g, const char* c) {
    BotStats s;
    if (bot_stats(g, c, &s))
        fprintf(stderr, "[g0] stats mana=%d/%d gold=%d bank=%d statpts=%d skillpts=%d str=%d dex=%d vit=%d ene=%d minDur=%d%%\n", s.mana, s.maxmana, s.gold, s.goldBank,
                s.statPoints, s.skillPoints, s.str, s.dex, s.vit, s.ene, s.minDurPct);
    BotItem it[64];
    const int ni = bot_items(g, c, it, 64);
    for (int i = 0; i < ni; i++)
        fprintf(stderr, "[g0] item id=%u code=%s kind=%d tier=%d loc=%d cell=(%d,%d) body=%d qty=%d dur=%d%%\n", it[i].id, it[i].code, it[i].kind, it[i].tier, it[i].loc,
                it[i].x, it[i].y, it[i].bodyLoc, it[i].qty, it[i].durPct);
    BotSkill sk[64];
    const int nk = bot_skills(g, c, sk, 64);
    for (int i = 0; i < nk; i++) fprintf(stderr, "[g0] skill id=%d level=%d bonus=%d\n", sk[i].id, sk[i].level, sk[i].bonus);
    BotMonster ms[16];
    const int nm = bot_monsters(g, c, 400, ms, 16);
    for (int i = 0; i < nm; i++) {
        BotMonsterInfo mi;
        if (bot_monster_info(g, c, ms[i].id, &mi))
            fprintf(stderr, "[g0] monster id=%u class=%d align=%d level=%d special=%d unique=%d support=%d never=%d fly=%d npc=%d physImm=%d\n", ms[i].id, mi.classId,
                    mi.alignment, mi.level, mi.special, mi.unique, mi.supportCaster, mi.neverCount, mi.flying, mi.npc, mi.physImmune);
    }
}

// Objects near the player: same room walk as bot_monsters, unit type 2 (D2Common/D2UnitStrc.h:131). Class id = Objects.txt row.
extern "C" int bot_objects(const char* g, const char* c, int maxDist, BotObject* out, int cap) {
    int n = 0;
    int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        tagPOINT me = {};
        D2Common::Units::GetCoords(p, &me);
        D2RoomStrc* room = D2Common::Units::UNITS_GetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 2) continue;
                tagPOINT pt = {};
                D2Common::Units::GetCoords(u, &pt);
                const int dx = pt.x - me.x, dy = pt.y - me.y;
                if (dx * dx + dy * dy > maxDist * maxDist || n >= cap) continue;
                out[n++] = BotObject{u->nUnitGUID, u->nClassId, pt.x, pt.y, (int)u->eAnimMode.eMonsterMode};
            }
        }
        return 1;
    });
    return ok ? n : -1;
}

// Own anim mode (union view: player mode). D2UnitStrc.h:118-121.
extern "C" int bot_self_mode(const char* g, const char* c) {
    int m = -1;
    withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) { m = (int)p->eAnimMode.eMonsterMode; return 1; });
    return m;
}

// ---- Faster than real time (server thread only; see docs/SPEED.md) ----
extern "C" void bot_set_frame_rate(int fps) { GS::GAME_SetFrameRate(fps); }
extern "C" int bot_game_frame(const char* g) {
    char name[32]; strncpy(name, g, sizeof name - 1); name[sizeof name - 1] = 0;
    const uint32_t token = GS::QSERVER_FindGameTokenByName(name);
    if (!token) return -1;
    ::SGAMEDATA* pGame = GS::QSERVER_FindAndLockGame(token);
    if (!pGame) return -1;
    const int f = pGame->dwGameFrame;
    GS::Unlock(pGame);
    return f;
}
// One extra server pass: network in, at most one game frame (when one is due), network out.
extern "C" void bot_pump_pass(void) {
    GS::NET_D2GS_SERVER_HandleAnyIncomingPacket();
    GS::SrvProcessAllGames(0);
    GS::QSERVER_DispatchAndCleanup(nullptr, 0);
}
