// State reads of the bot API (see bot_api.h). This file includes engine headers, so build.sh compiles
// it with the exact flags of the engine's own ServerApi.cpp rule. Sources are cited in docs/API_NOTES.md;
// engine paths below are relative to the Redivivus "Source" directory at the pinned commit.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Drlg/D2DrlgCoordsStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Monster/Create.h"
#include "Source/D2Lang/D2Lang.h"
#include "bot_api.h"

// Extra fields of the core reads, filled in bot_ext.cpp.
void bot_ext_stats(::SGAMEDATA* pGame, D2UnitStrc* p, BotStats* o);
void bot_ext_monster(D2UnitStrc* u, BotMonster* bm);
void bot_ext_monster_info(D2UnitStrc* u, BotMonsterInfo* o);
void bot_ext_item(::SGAMEDATA* pGame, D2UnitStrc* p, D2UnitStrc* it, BotItem* b);
void bot_ext_ground(::SGAMEDATA* pGame, D2UnitStrc* p, D2UnitStrc* u, BotGroundItem* o);

// Engine functions whose declarations live in headers this translation unit cannot include (the
// engine's module gates forbid them outside their own module). The signatures are copied from the
// headers named next to each one.
namespace D2Common::Units {
void __stdcall GetCoords(struct D2UnitStrc* pUnit, POINT* pPoint);         // Units/Units.h:63
struct D2RoomStrc* __stdcall UnitGetRoom(struct D2UnitStrc* pUnit);      // Units/Units.h:69
}
namespace D2Common::Collision {
eCollisionFlags __stdcall CheckCollisionBlockPlayerMissile(struct D2RoomStrc* pRoom, int32_t nX, int32_t nY,
                                                            eCollisionFlags eCollisionFlag);  // Collision.h:58
}
namespace D2Common::INVENTORY::Inventory {
struct D2UnitStrc* __stdcall GetFirstItem(struct D2InventoryStrc* pInventory);  // Inventory/Inventory.h:210
struct D2UnitStrc* __stdcall GetNextItem(struct D2UnitStrc* pUnit);            // Inventory/Inventory.h:295
struct D2UnitStrc* __stdcall GetItemByGridOffset(struct D2InventoryStrc* pInventory, int32_t nGridOffset);  // Inventory/Inventory.h:229
}
namespace D2Common::ITEMS::Items {
uint32_t __stdcall GetItemsTxtCode(struct D2UnitStrc* pUnit);  // Items/Items.h:455
uint32_t __stdcall ITEMSIsA(struct D2UnitStrc* pUnit, eD2ItemTypes eItemType);  // Items/Items.h:490
}
namespace D2Common::Stats::StatsEx {
int __stdcall GetBaseStatValue(struct D2StatListExStrc* pStatList, eD2UnitStat eUnitStat, uint32_t nLayer);  // Stats/StatsEx.h:91
}

// Declarations copied from headers whose module gates keep them out of this translation unit, as above.
namespace D2Game::UNIT::SUnit {
BOOL __fastcall RelocateUnit(::SGAMEDATA* pGame, struct D2UnitStrc* pUnit, struct D2RoomStrc* pRoom, uint32_t nX, uint32_t nY,
                                   int32_t bFindFreeSpace, int32_t nRelocMode);  // Unit/SUnit.h:156
struct D2UnitStrc* __fastcall SpawnUnitByType(::SGAMEDATA* pGame, struct D2RoomStrc* pRoom, eD2UnitType eUnitType, int nClassId, int32_t nX,
                                              int32_t nY, int32_t bInitItem, uint32_t dwParam8);  // Unit/SUnit.h:166
}
namespace D2Game::ITEMS::Items::Drop {
struct D2UnitStrc* __fastcall RewardItemToDrop(::SGAMEDATA* pGame, struct D2UnitStrc* pUnit, eD2ItemQuality eQuality, int32_t* pnItemLevel,
                                                    struct D2ItemGenContextStrc* pItemGenContextOut, int32_t nItemTypeFilter,
                                                    int32_t bSkipRarityRoll);  // Items/Items/Drop.h:149
}
namespace D2Game::SKILLS::SkillsServer {
struct D2UnitStrc* __fastcall DropItemByCode(::SGAMEDATA* pGame, struct D2UnitStrc* pUnit, uint32_t szItemCode,
                                             eD2ItemQuality eQuality);  // Skills/SkillsServer.h:217
}
namespace D2Game::GAME::Level {
void __fastcall InitLevel(::SGAMEDATA* pGame, struct D2UnitStrc* pUnit, eD2LevelId eLevel, int32_t nMasks);  // Game/Level.h:41
}

namespace GS = D2Game::GAME::Server;

namespace {

// Unit types (D2Common/D2UnitStrc.h:131) and stat ids (D2Headers/d2_enums.h:14589-14660).
enum { kUnitMonster = 1, kUnitObject = 2, kUnitItem = 4 };
enum {
    kStatStr = 0, kStatEne = 1, kStatDex = 2, kStatVit = 3, kStatStatPts = 4, kStatSkillPts = 5,
    kStatLife = 6, kStatMaxLife = 7, kStatMana = 8, kStatMaxMana = 9, kStatLevel = 12, kStatXp = 13,
    kStatGold = 14, kStatGoldBank = 15, kStatPhysResist = 36, kStatQuantity = 70, kStatDur = 72, kStatMaxDur = 73
};
// Item animation modes (D2Headers/d2_enums.h:3100-3108).
enum { kItemInContainer = 0, kItemEquipped = 1, kItemInBelt = 2, kItemOnGround = 3 };

// The unit's full value of a stat: its own points plus every attached stat list (worn items, an item's magic properties, auras).
// StatsEx::GetUnitStat reads the unit's own list only: life without the equipment, and no magic property on any item.
int stat(D2UnitStrc* u, uint32_t s) { return u ? D2Common::Stats::StatsEx::StatsGetCurrentStat(u, (eD2UnitStat)s, 0) : 0; }
// Life and mana stats are fixed point with 8 fractional bits.
int wholePoints(int raw) { return raw >> 8; }
auto tables() -> decltype(D2Common::ITEMS::Items::sgptDataTable) { return D2Common::ITEMS::Items::sgptDataTable; }

// Why the last read returned nothing (see bot_last_error). Server thread only, like the reads.
BotStatus g_status = BOT_OK;

// Finds a game by name and locks it, runs fn(game), unlocks. Returns fn's result, or `missing`
// when the game is not found.
template <class F> int withGame(const char* gameName, int missing, F fn) {
    if (!gameName) { g_status = BOT_NO_GAME; return missing; }
    char name[32];
    strncpy(name, gameName, sizeof name - 1);
    name[sizeof name - 1] = 0;
    const uint32_t token = GS::QServerFindGameTokenByName(name);
    if (!token) { g_status = BOT_NO_GAME; return missing; }
    ::SGAMEDATA* pGame = GS::QServerFindAndLockGame(token);
    if (!pGame) { g_status = BOT_GAME_BUSY; return missing; }
    g_status = BOT_OK;
    const int r = fn(pGame);
    GS::Unlock(pGame);
    return r;
}

// As withGame, then finds the character's unit and runs fn(game, player).
template <class F> int withPlayer(const char* gameName, const char* charName, int missing, F fn) {
    if (!charName) { g_status = BOT_NO_PLAYER; return missing; }
    return withGame(gameName, missing, [&](::SGAMEDATA* pGame) {
        for (D2ClientStrc* c = pGame->pClient; c; c = c->pNext)
            if (c->pPlayer && strcmp(c->szCharName, charName) == 0) {
                const int r = fn(pGame, c->pPlayer);
                g_status = r == missing ? BOT_NO_DATA : BOT_OK;
                return r;
            }
        g_status = BOT_NO_PLAYER;
        return missing;
    });
}

// Calls fn(unit) for each unit of the given type in the rooms loaded around the player (the
// player's room and its neighbours, D2RoomStrc::ppRoomList). Stops early when fn returns false.
template <class F> void forEachUnitNear(D2UnitStrc* player, int unitType, F fn) {
    D2RoomStrc* room = D2Common::Units::UnitGetRoom(player);
    if (!room || !room->ppRoomList) return;
    for (uint32_t i = 0; i < room->nRoomListCount; i++) {
        D2RoomStrc* r = room->ppRoomList[i];
        for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext)
            if ((int)u->eUnitType == unitType && !fn(u)) return;
    }
}

tagPOINT coords(D2UnitStrc* u) {
    tagPOINT pt = {};
    D2Common::Units::GetCoords(u, &pt);
    return pt;
}

bool within(const tagPOINT& a, const tagPOINT& b, int maxDist) {
    const long dx = a.x - b.x, dy = a.y - b.y;
    return dx * dx + dy * dy <= (long)maxDist * maxDist;
}

// The level record of levelId among the levels loaded next to the player's level, or nullptr.
D2DrlgLevelStrc* findLevel(D2UnitStrc* player, int levelId) {
    D2RoomStrc* r = D2Common::Units::UnitGetRoom(player);
    if (!r || !r->pRoomEx || !r->pRoomEx->pLevel) return nullptr;
    // From the head of the act's level list (D2DrlgStrc::pLevel, the latest level built), not from the player's level: the list
    // runs from newer to older levels, so a level built after the player's one was never found (the Tamoe Highland seen from the
    // Monastery Gate, live: no rectangle, and the brain walked back into the level it had just left).
    D2DrlgStrc* d = r->pRoomEx->pLevel->pDrlg;
    for (D2DrlgLevelStrc* l = d && d->pLevel ? d->pLevel : r->pRoomEx->pLevel; l; l = l->pLevelNext)
        if ((int)l->eD2LevelId == levelId) return l;
    return nullptr;
}

int warpCount(const D2DrlgLevelStrc* l) {
    const int n = l->sWarpCoordinates.nEntriesCount;
    return n < 0 ? 0 : n > BOT_MAX_WARPS ? BOT_MAX_WARPS : n;
}

bool arrayArgsOk(const void* out, int cap) { return cap >= 0 && (out || cap == 0); }

// Static path of an item: D2UnitStrc::pPath.pStaticPath -> D2StaticPathStrc {pRoom, nScreenX, nScreenY,
// nPosX, nPosY} (D2Common/D2Common.h:7680-7685). Local mirror because D2Common.h cannot be included
// here; this build uses 8-byte pointers, so fields are read by name, never by 32-bit offset.
struct StaticPathMirror {
    void* pRoom;
    int nScreenX, nScreenY, nPosX, nPosY;
};
void itemCell(D2UnitStrc* it, int* x, int* y) {
    const StaticPathMirror* sp = (const StaticPathMirror*)it->pPath.pStaticPath;
    *x = sp ? sp->nPosX : 0;
    *y = sp ? sp->nPosY : 0;
}

int durPct(D2UnitStrc* it) {
    const int mx = stat(it, kStatMaxDur), cur = stat(it, kStatDur);
    return mx > 0 ? cur * 100 / mx : -1;
}

// Support caster (shaman) class ids: D2Headers/d2_enums.h:3895-3899, 4084-4085, 4398-4400.
bool isSupportCaster(int id) {
    switch (id) {
    case 58: case 59: case 60: case 61: case 62: case 278: case 279: case 645: case 646: case 647: return true;
    }
    return false;
}

// Item code (4 characters, space padded, then trimmed) and quality of an item unit.
void itemCodeAndQuality(D2UnitStrc* it, char code[5], int* quality) {
    const uint32_t c = D2Common::ITEMS::Items::GetItemsTxtCode(it);
    memcpy(code, &c, 4);
    code[4] = 0;
    for (int i = 3; i >= 0 && code[i] == ' '; i--) code[i] = 0;
    *quality = it->pUnitData.pUnitDataItem ? (int)it->pUnitData.pUnitDataItem->eQuality : 0;
}

// UTF-16 string from the engine into a NUL-terminated UTF-8 buffer of cap bytes.
void utf16ToUtf8(const uint16_t* s, char* out, int cap) {
    int n = 0;
    for (; s && *s; s++) {
        uint32_t c = *s;
        if (c >= 0xD800 && c <= 0xDBFF && s[1] >= 0xDC00 && s[1] <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (s[1] - 0xDC00); s++; }
        char b[4];
        int k;
        if (c < 0x80) { b[0] = (char)c; k = 1; }
        else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3F)); k = 2; }
        else if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 0x3F)); b[2] = (char)(0x80 | (c & 0x3F)); k = 3; }
        else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 0x3F)); b[2] = (char)(0x80 | (c >> 6 & 0x3F)); b[3] = (char)(0x80 | (c & 0x3F)); k = 4; }
        if (n + k > cap - 1) break;
        memcpy(out + n, b, k);
        n += k;
    }
    out[n] = 0;
}

// The game's string for a string table index, as UTF-8 (empty when the index is 0 or unknown).
std::string localeText(int idx) {
    if (idx <= 0) return "";
    const uint16_t* s = D2Lang::StrTable::strtable::GetLocaleString((uint16_t)idx);
    char buf[96];
    if (!s || !*s) return "";
    utf16ToUtf8(s, buf, sizeof buf);
    return buf;
}

// Name of an item as the game shows it, from the data tables: the unique or set name; the two words of a rare
// name (D2UnitDataItemStrc rare prefix and suffix, RareAffix names); the magic prefix, base name and suffix;
// else the base name from Items.txt (D2ItemsTxt::wNameStr). Superior and low quality items get a
// "Superior" or "Low quality" prefix of this API (the game's own prefixes come from other tables).
void itemName(D2UnitStrc* it, char out[64]) {
    out[0] = 0;
    auto* t = tables();
    D2UnitDataItemStrc* d = it->pUnitData.pUnitDataItem;
    if (!t || !d) return;
    const D2ItemsTxt* base = D2Common::DATATBLS::ItemTbls::ItemsGetLine(it->nClassId);
    std::string name = base ? localeText(base->wNameStr) : "";
    if (d->eQuality == 7 && t->pTxtUniqueItems && d->nFileIndex >= 0 && d->nFileIndex < t->nTxtUniqueItemsSize) {
        const std::string u = localeText(t->pTxtUniqueItems[d->nFileIndex].wNameStr);
        if (!u.empty()) name = u;
    } else if (d->eQuality == 5 && t->pTxtSetItems && d->nFileIndex >= 0 && d->nFileIndex < t->nTxtSetItemsSize) {
        const std::string s = localeText(t->pTxtSetItems[d->nFileIndex].stringId);
        if (!s.empty()) name = s;
    } else if (d->eQuality == 6 || d->eQuality == 8) {
        auto* pre = d->wRarePrefix ? D2Common::DATATBLS::ItemTbls::RareAffixesGetLine(d->wRarePrefix) : nullptr;
        auto* suf = d->wRareSuffix ? D2Common::DATATBLS::ItemTbls::RareAffixesGetLine(d->wRareSuffix) : nullptr;
        const std::string r = (pre ? localeText(pre->wNameStrId) : "") + (pre && suf ? " " : "") + (suf ? localeText(suf->wNameStrId) : "");
        if (!r.empty()) name = r;
    } else if (d->eQuality == 4) {
        auto* pre = d->wMagicPrefix[0] ? D2Common::DATATBLS::ItemTbls::MagicaffixesGetLine(d->wMagicPrefix[0]) : nullptr;
        auto* suf = d->wMagicSuffix[0] ? D2Common::DATATBLS::ItemTbls::MagicaffixesGetLine(d->wMagicSuffix[0]) : nullptr;
        if (pre) name = localeText(pre->wNameStr) + " " + name;
        if (suf) name += " " + localeText(suf->wNameStr);
    } else if (d->eQuality == 3) {
        name = "Superior " + name;
    } else if (d->eQuality == 1) {
        name = "Low quality " + name;
    }
    snprintf(out, 64, "%s", name.c_str());
}


}  // namespace

// itemName for bot_ext.cpp (not part of the API).
void botItemName(D2UnitStrc* it, char out[64]) { itemName(it, out); }

// ---- Self ------------------------------------------------------------------------------------

extern "C" int bot_self(const char* g, const char* c, BotSelf* out) {
    if (!out) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const tagPOINT pt = coords(p);
        out->uid = p->nUnitGUID;
        out->x = pt.x;
        out->y = pt.y;
        out->life = wholePoints(stat(p, kStatLife));
        out->maxlife = wholePoints(stat(p, kStatMaxLife));
        out->level = stat(p, kStatLevel);
        out->xp = (uint32_t)stat(p, kStatXp);
        return 1;
    });
}

extern "C" int bot_stats(const char* g, const char* c, BotStats* out) {
    if (!out) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        out->mana = wholePoints(stat(p, kStatMana));
        out->maxmana = wholePoints(stat(p, kStatMaxMana));
        out->gold = stat(p, kStatGold);
        out->goldBank = stat(p, kStatGoldBank);
        out->statPoints = stat(p, kStatStatPts);
        out->skillPoints = stat(p, kStatSkillPts);
        auto base = [&](int s) { return D2Common::Stats::StatsEx::GetBaseStatValue(p->pStatsEx, (eD2UnitStat)s, 0); };
        out->str = base(kStatStr);
        out->ene = base(kStatEne);
        out->dex = base(kStatDex);
        out->vit = base(kStatVit);
        out->strTotal = stat(p, kStatStr);
        out->eneTotal = stat(p, kStatEne);
        out->dexTotal = stat(p, kStatDex);
        out->vitTotal = stat(p, kStatVit);
        out->minDurPct = 100;
        namespace Inv = D2Common::INVENTORY::Inventory;
        for (D2UnitStrc* it = p->pInventory ? Inv::GetFirstItem(p->pInventory) : nullptr; it; it = Inv::GetNextItem(it)) {
            if (it->eAnimMode.eItemMode != kItemEquipped) continue;
            const int d = durPct(it);
            if (d >= 0 && d < out->minDurPct) out->minDurPct = d;
        }
        bot_ext_stats(pGame, p, out);
        return 1;
    });
}

// Own animation mode: the player view of the D2UnitStrc mode union (D2Common/D2UnitStrc.h:118-121).
extern "C" int bot_self_mode(const char* g, const char* c) {
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) { return (int)p->eAnimMode.eMonsterMode; });
}

// ---- Monsters --------------------------------------------------------------------------------

extern "C" int bot_monsters(const char* g, const char* c, int maxDist, BotMonster* out, int cap) {
    if (!arrayArgsOk(out, cap)) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const tagPOINT me = coords(p);
        int n = 0;
        forEachUnitNear(p, kUnitMonster, [&](D2UnitStrc* u) {
            if (n >= cap) return false;
            const tagPOINT pt = coords(u);
            if (!within(pt, me, maxDist)) return true;
            const int raw = stat(u, kStatLife);
            out[n++] = BotMonster{u->nUnitGUID, (int)u->nClassId, pt.x, pt.y, wholePoints(raw), raw,
                                  (int)u->eAnimMode.eMonsterMode, wholePoints(stat(u, kStatMaxLife))};
            bot_ext_monster(u, &out[n - 1]);
            return true;
        });
        return n;
    });
}

extern "C" int bot_monster_info(const char* g, const char* c, uint32_t guid, BotMonsterInfo* out) {
    if (!out) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        int found = 0;
        forEachUnitNear(p, kUnitMonster, [&](D2UnitStrc* u) {
            if (u->nUnitGUID != guid || !u->pUnitData.pUnitDataMonster) return true;
            const D2UnitDataMonsterStrc* md = u->pUnitData.pUnitDataMonster;
            const D2MonStatsTxt* t = md->pMonStatsTxt;
            const int type = md->eMonsterType;  // MONTYPE_* flags, D2Headers/d2_enums.h:2344-2351
            memset(out, 0, sizeof *out);
            out->classId = (int)u->nClassId;
            out->alignment = t ? t->Align : 0;
            out->level = stat(u, kStatLevel);
            out->unique = (type & (MONTYPE_SUPERUNIQUE | MONTYPE_UNIQUE)) != 0;
            out->special = (type & (MONTYPE_SUPERUNIQUE | MONTYPE_CHAMPION | MONTYPE_UNIQUE)) != 0;
            out->supportCaster = isSupportCaster((int)u->nClassId);
            if (t) {
                out->neverCount = t->neverCount;
                out->flying = t->flying;
                out->npc = t->npc;
            }
            out->physImmune = stat(u, kStatPhysResist) >= 100;
            bot_ext_monster_info(u, out);
            found = 1;
            return false;
        });
        return found;
    });
}

// MonStats.txt hit points, Normal difficulty: D2MonStatsTxt::aMinHP/aMaxHP (D2Common/D2MonStatsTxt.h:126-127),
// records sgptDataTable->pTxtMonStats, count nTxtMonStatsSize (D2Common/D2Common.h:643-645).
extern "C" int bot_monster_hp_range(int classId, int* low, int* high) {
    auto* t = tables();
    if (!low || !high || !t || !t->pTxtMonStats || classId < 0 || classId >= t->nTxtMonStatsSize) return 0;
    const D2MonStatsTxt* m = t->pTxtMonStats + classId;
    *low = m->aMinHP[0];
    *high = m->aMaxHP[0];
    return 1;
}

// Name: D2MonStatsTxt::NameStr (D2Common/D2MonStatsTxt.h:36), a string table index resolved with
// D2Lang GetLocaleString, as the server does for its own messages (D2Game/Game/Server.cpp:1575).
extern "C" int bot_monster_name(int classId, char* out, int cap) {
    auto* t = tables();
    if (!out || cap <= 0 || !t || !t->pTxtMonStats || classId < 0 || classId >= t->nTxtMonStatsSize) return 0;
    const uint16_t* s = D2Lang::StrTable::strtable::GetLocaleString(t->pTxtMonStats[classId].NameStr);
    if (!s || !*s) return 0;
    utf16ToUtf8(s, out, cap);
    return 1;
}

// D2SuperUniquesTxt::Name is a string id, like D2MonStatsTxt::NameStr.
extern "C" int bot_super_unique_name(int superUnique, char* out, int cap) {
    auto* t = tables();
    if (!t || !t->pTxtSuperUniques || superUnique < 0 || superUnique >= t->nTxtSuperUniquesSize) return 0;
    return bot_string((uint16_t)t->pTxtSuperUniques[superUnique].Name, out, cap);
}

extern "C" int bot_string(int stringId, char* out, int cap) {
    if (!out || cap <= 0 || stringId < 0 || stringId > 0xFFFF || !tables()) return 0;
    const uint16_t* s = D2Lang::StrTable::strtable::GetLocaleString((uint16_t)stringId);
    if (!s || !*s) return 0;
    utf16ToUtf8(s, out, cap);
    return 1;
}

// D2SkillsTxt::skilldesc indexes pTxtSkillDesc (D2Common/Skills/Skills.inline.h GetSkillDescription); D2SkillDescTxt
// skillpage, skillrow, skillcolumn and strName (D2Common/Skills/Skills.h:663-671).
extern "C" int bot_skill_desc(int skillId, BotSkillDesc* out) {
    auto* t = tables();
    if (!out || !t || !t->pTxtSkills || !t->pTxtSkillDesc || skillId < 0 || skillId >= t->nTxtSkillsCount) return 0;
    const int d = (int)t->pTxtSkills[skillId].skilldesc;
    if (d < 0 || d >= t->nTxtSkillDescSize) return 0;
    const D2SkillDescTxt& s = t->pTxtSkillDesc[d];
    out->page = s.skillpage; out->row = s.skillrow; out->col = s.skillcolumn; out->name[0] = 0;
    if (const uint16_t* w = D2Lang::StrTable::strtable::GetLocaleString(s.strName)) utf16ToUtf8(w, out->name, (int)sizeof out->name);
    return 1;
}

// Name: D2LevelsTxt::LevelName (D2Common/Skills/Skills.h:251-289), records sgptDataTable->pTxtLevels,
// count nTxtLevelsSize (D2Common/D2Common.h:723-724). Levels.txt rows are indexed by level id.
extern "C" int bot_level_name(int levelId, char* out, int cap) {
    auto* t = tables();
    if (!out || cap <= 0 || !t || !t->pTxtLevels || levelId < 0 || levelId >= t->nTxtLevelsSize) return 0;
    const D2LevelsTxt& l = t->pTxtLevels[levelId];
    if (l.Id != levelId || !l.LevelName[0]) return 0;
    snprintf(out, (size_t)cap, "%.*s", (int)sizeof l.LevelName, l.LevelName);
    return 1;
}

// ---- Items and skills ------------------------------------------------------------------------

extern "C" int bot_items(const char* g, const char* c, BotItem* out, int cap) {
    if (!arrayArgsOk(out, cap)) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        namespace Inv = D2Common::INVENTORY::Inventory;
        int n = 0;
        auto fill = [&](D2UnitStrc* it) {
            BotItem& b = out[n++];
            memset(&b, 0, sizeof b);
            b.id = it->nUnitGUID;
            itemCodeAndQuality(it, b.code, &b.quality);
            itemName(it, b.name);
            b.kind = bot_item_kind(b.code, &b.tier);
            const uint32_t m = it->eAnimMode.eItemMode;
            b.loc = m == kItemInContainer ? BIL_INVENTORY : m == kItemEquipped ? BIL_EQUIPPED : m == kItemInBelt ? BIL_BELT : BIL_OTHER;
            itemCell(it, &b.x, &b.y);
            if (m == kItemEquipped && it->pUnitData.pUnitDataItem) b.bodyLoc = (int)it->pUnitData.pUnitDataItem->eBodyLoc;
            b.qty = stat(it, kStatQuantity);
            // An empty tome has quantity 0: reporting 1 made bots read empty Town Portal tomes again and again (no portal).
            const bool tome = b.kind == BIK_TP_TOME || b.kind == BIK_ID_TOME;
            if (b.qty < 1 && !tome) b.qty = 1;
            if (b.qty < 0) b.qty = 0;
            b.durPct = durPct(it);
            bot_ext_item(pGame, p, it, &b);
        };
        for (D2UnitStrc* it = p->pInventory ? Inv::GetFirstItem(p->pInventory) : nullptr; it && n < cap; it = Inv::GetNextItem(it)) fill(it);
        // The item held on the cursor may not be in the inventory list: add it when missing.
        D2UnitStrc* cur = p->pInventory ? p->pInventory->pCursorItem : nullptr;
        if (cur && n < cap) {
            bool seen = false;
            for (int i = 0; i < n; i++) seen |= out[i].id == cur->nUnitGUID;
            if (!seen) fill(cur);
        }
        return n;
    });
}

// Ground items: unit type 4 in animation mode 3 "Ground" (D2Headers/d2_enums.h:3100-3108), position from the
// item's static path like the inventory cell above.
extern "C" int bot_ground_items(const char* g, const char* c, int maxDist, BotGroundItem* out, int cap) {
    if (!arrayArgsOk(out, cap)) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        const tagPOINT me = coords(p);
        int n = 0;
        forEachUnitNear(p, kUnitItem, [&](D2UnitStrc* u) {
            if (n >= cap) return false;
            if ((int)u->eAnimMode.eItemMode != kItemOnGround) return true;
            BotGroundItem b = {};
            b.id = u->nUnitGUID;
            itemCodeAndQuality(u, b.code, &b.quality);
            itemName(u, b.name);
            b.qty = stat(u, kStatGold) > 0 ? stat(u, kStatGold) : 1;
            itemCell(u, &b.x, &b.y);
            bot_ext_ground(pGame, p, u, &b);
            if (within(tagPOINT{b.x, b.y}, me, maxDist)) out[n++] = b;
            return true;
        });
        return n;
    });
}

// Skill list: pSkillsList->pFirstSkill, D2SkillStrc::pNext/pRecord/nLevel (D2Common/D2SkillStrc.h:23-40).
// The bonus is the engine's own total (D2Common::Skills::GetSkillBonus), not the raw nLevelBonus field. weaponBlocked is the
// engine's own weapon test: D2Common::Skills::CanUseSkill returns 2 when the item types (itypea/etypea) or quantity do not fit.
extern "C" int bot_skills(const char* g, const char* c, BotSkill* out, int cap) {
    if (!arrayArgsOk(out, cap)) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        int n = 0;
        for (D2SkillStrc* s = p->pSkillsList ? p->pSkillsList->pFirstSkill : nullptr; s && n < cap; s = s->pNext)
            if (s->pRecord && s->nOwnerGUID == -1)   // the charges of an item are entries of their own, with the level of the charge
                out[n++] = BotSkill{s->pRecord->skill, (int)s->nLevel, D2Common::Skills::GetSkillBonus(p, (eD2Skills)s->pRecord->skill),
                                    D2Common::Skills::CanUseSkill(p, s) == 2 ? 1 : 0};
        return n;
    });
}

// D2Common Skills.cpp sCheckItemTypeRequirement without its ammunition and broken-item branches: may `it` go in a hand with
// `other` in the other hand? Hand 0 checks etypea1/2 and itypea1..3, hand 1 etypeb1/2 and itypeb1..3 (D2SkillsTxt +0x18..+0x2A).
// ITEMSIsA is the engine's type test, equivalences included (a javelin is a spear).
static bool skillHandFits(const D2SkillsTxt& k, D2UnitStrc* it, D2UnitStrc* other, int hand) {
    using D2Common::ITEMS::Items::ITEMSIsA;
    const short inc[3] = {hand ? k.itypeb1 : k.itypea1, hand ? k.itypeb2 : k.itypea2, hand ? k.itypeb3 : k.itypea3};
    const short exc[2] = {hand ? k.etypeb1 : k.etypea1, hand ? k.etypeb2 : k.etypea2};
    constexpr int kWeapon = 45, kMelee = 46, kHandToHand = 67;   // ITEMTYPE_Weapon, ITEMTYPE_MeleeWeapon, ITEMTYPE_HandtoHand
    if (!it) {
        if (exc[0] <= 0 && inc[0] <= 0) return true;
        // The engine reads itypea1 and itypeb1 here whatever the hand.
        const bool bare = (k.itypea1 == kWeapon || k.itypea1 == kMelee || k.itypea1 == kHandToHand) && k.itypeb1 <= 0;
        return bare && !(other && ITEMSIsA(other, (eD2ItemTypes)kWeapon));
    }
    for (short e : exc) { if (e <= 0) break; if (ITEMSIsA(it, (eD2ItemTypes)e)) return false; }
    for (int i = 0; i < 3; i++) {
        if (inc[i] <= 0) return i == 0;
        if (ITEMSIsA(it, (eD2ItemTypes)inc[i])) return true;
    }
    return false;
}

// Would the skill pass the engine's weapon type test (sCheckWeaponRequirements: both ways round) with this item in the weapon
// hand and the current left-hand item kept? The item may be anywhere the player holds it.
extern "C" int bot_item_skill_fit(const char* g, const char* c, uint32_t itemId, int skill) {
    auto* t = tables();
    if (!t || !t->pTxtSkills || skill < 0 || skill >= t->nTxtSkillsCount) return -1;
    const D2SkillsTxt& k = t->pTxtSkills[skill];
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        namespace Inv = D2Common::INVENTORY::Inventory;
        D2UnitStrc* cand = nullptr;
        for (D2UnitStrc* it = p->pInventory ? Inv::GetFirstItem(p->pInventory) : nullptr; it; it = Inv::GetNextItem(it))
            if (it->nUnitGUID == itemId) cand = it;
        if (!cand) return -1;
        if (k.etypea1 <= 0 && k.itypea1 <= 0) return 1;
        D2UnitStrc* left = p->pInventory ? Inv::GetItemByGridOffset(p->pInventory, 5) : nullptr;
        if (left == cand) left = nullptr;
        const bool ok = (skillHandFits(k, cand, left, 0) && skillHandFits(k, left, cand, 1)) ||
                        (skillHandFits(k, cand, left, 1) && skillHandFits(k, left, cand, 0));
        return ok ? 1 : 0;
    });
}

// Skills.txt "town" column: D2SkillsTxt::InTown (D2Common/D2Common.h:7389).
extern "C" int bot_skill_town(int skill) {
    auto* t = tables();
    if (!t || !t->pTxtSkills || skill < 0 || skill >= t->nTxtSkillsCount) return -1;
    return t->pTxtSkills[skill].InTown ? 1 : 0;
}

// ---- Level and map ---------------------------------------------------------------------------

// Level id of the player's room: DrlgRoomGetLevelIdFromRoom (D2Common/Dungeon/Dungeon.h:101).
extern "C" int bot_level_id(const char* g, const char* c) {
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UnitGetRoom(p);
        return r ? (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(r) : -1;
    });
}

// Level chain D2DrlgLevelStrc::pLevelNext, rectangle sCoordinatesAndSize (tiles), warps sWarpCoordinates
// (D2Common/Drlg/D2DrlgLevelStrc.h:43-45,69,79,83). Rectangle points are converted to engine
// coordinates (tile * 5); warp points are already in engine coordinates.
extern "C" int bot_level_point(const char* g, const char* c, int levelId, int which, int* x, int* y) {
    if (!x || !y || which < BOT_POINT_CENTRE || which > BOT_POINT_CORNER_MAX_X_MAX_Y) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = findLevel(p, levelId);
        if (!l) return 0;
        const int rx = l->sCoordinatesAndSize.WorldPosition.x, ry = l->sCoordinatesAndSize.WorldPosition.y;
        const int rw = l->sCoordinatesAndSize.WorldSize.x, rh = l->sCoordinatesAndSize.WorldSize.y;
        if (which == BOT_POINT_FIRST_WARP) {
            if (warpCount(l) < 1) return 0;
            *x = l->sWarpCoordinates.anX[0];
            *y = l->sWarpCoordinates.anY[0];
        } else if (which == BOT_POINT_CENTRE) {
            *x = (rx + rw / 2) * 5;
            *y = (ry + rh / 2) * 5;
        } else {
            const int k = which - BOT_POINT_CORNER_MIN_X_MIN_Y, inset = 8;
            *x = ((k & 1) ? rx + rw - inset : rx + inset) * 5;
            *y = ((k & 2) ? ry + rh - inset : ry + inset) * 5;
        }
        return 1;
    });
}

extern "C" int bot_level_warps(const char* g, const char* c, int levelId, int* xs, int* ys, int cap) {
    if (cap < 0 || (cap > 0 && (!xs || !ys))) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const D2DrlgLevelStrc* l = findLevel(p, levelId);
        if (!l) return -1;
        int n = 0;
        for (; n < warpCount(l) && n < cap; n++) {
            xs[n] = l->sWarpCoordinates.anX[n];
            ys[n] = l->sWarpCoordinates.anY[n];
        }
        return n;
    });
}

// Room bounds: D2RoomStrc::sCoords (D2Common/D2RoomStrc.h:59, D2DrlgRoomCoordsStrc.h:20-24). Per cell:
// CheckCollisionBlockPlayerMissile with COLLIDE_BLOCK_PLAYER | COLLIDE_WALL (D2Common/Collision.h:58).
extern "C" int bot_collision(const char* g, const char* c, int x0, int y0, int w, int h, uint8_t* out) {
    if (!out || w <= 0 || h <= 0) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 0;
        memset(out, 0, (size_t)w * (size_t)h);
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            if (!r || !r->pCollisionGrid) continue;
            const int rx = r->sCoords.dwXStart, ry = r->sCoords.dwYStart, rw = r->sCoords.dwXSize, rh = r->sCoords.dwYSize;
            for (int y = (ry > y0 ? ry : y0); y < ry + rh && y < y0 + h; y++)
                for (int x = (rx > x0 ? rx : x0); x < rx + rw && x < x0 + w; x++) {
                    const eCollisionFlags f = D2Common::Collision::CheckCollisionBlockPlayerMissile(r, x, y, COLLIDE_BLOCK_PLAYER | COLLIDE_WALL);
                    out[(size_t)(y - y0) * w + (x - x0)] = f ? 1 : 2;
                }
        }
        return 1;
    });
}

// The state sSetTimeoutEffect sets (D2Game/Skills/SkillsServer.cpp:3500).
extern "C" int bot_skill_delayed(const char* g, const char* c) {
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        return D2Common::DATATBLS::ItemStats::StatsGetState(p, STATE_skilldelay) ? 1 : 0;
    });
}

// Skills::HasLineOfSight (D2Common/Skills/Skills.cpp:1998) with the mask of targeted skills, which holds the walls that stop missiles
// (gaMissileSrvDoFuncTable, D2Game/Missiles/MissilesMode.cpp:170).
extern "C" int bot_shot_clear(const char* g, const char* c, int x0, int y0, int x1, int y1) {
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return -1;
        return D2Common::Skills::HasLineOfSight(x0, y0, x1, y1, room, COLLIDE_WALL | COLLIDE_DOOR) ? 1 : 0;
    });
}

// ---- Objects ---------------------------------------------------------------------------------

extern "C" int bot_objects(const char* g, const char* c, int maxDist, BotObject* out, int cap) {
    if (!arrayArgsOk(out, cap)) return -1;
    return withPlayer(g, c, -1, [&](::SGAMEDATA*, D2UnitStrc* p) {
        const tagPOINT me = coords(p);
        int n = 0;
        forEachUnitNear(p, kUnitObject, [&](D2UnitStrc* u) {
            if (n >= cap) return false;
            const tagPOINT pt = coords(u);
            if (within(pt, me, maxDist)) out[n++] = BotObject{u->nUnitGUID, (int)u->nClassId, pt.x, pt.y, (int)u->eAnimMode.eMonsterMode};
            return true;
        });
        return n;
    });
}

// ---- Map seed --------------------------------------------------------------------------------

// SetForcedGameSeed (D2Game/Game/Server.cpp:434); seed of a running game: SGAMEDATA::pInitSeed.
extern "C" void bot_set_seed(uint32_t seed) { GS::SetForcedGameSeed(seed); }

extern "C" int bot_game_seed(const char* g, uint32_t* low, uint32_t* high) {
    if (!low || !high) return 0;
    return withGame(g, 0, [&](::SGAMEDATA* pGame) {
        *low = pGame->pInitSeed.nSeedLow;
        *high = pGame->pInitSeed.nSeedHigh;
        return 1;
    });
}

// ---- Faster than real time (docs/SPEED.md) ---------------------------------------------------

extern "C" void bot_set_frame_rate(int fps) { GS::SetFrameRate(fps); }

extern "C" int bot_game_frame(const char* g) {
    return withGame(g, -1, [&](::SGAMEDATA* pGame) { return (int)pGame->dwGameFrame; });
}

extern "C" void bot_pump_pass(void) {
    GS::HandleAnyIncomingPacket();
    GS::SrvProcessAllGames(0);
    GS::QServerDispatchAndCleanup(nullptr, 0);
}

// ---- Debug and test helpers ------------------------------------------------------------------

// SpawnMonsterAtRoomPos(game, room, x, y, classId, mode, radius, flags) (D2Game/Monster/Create.h);
// mode 1 = Neutral (D2Headers/d2_enums.h:3819).
extern "C" uint32_t bot_spawn_monster(const char* g, const char* c, int classId, int dx, int dy) {
    uint32_t guid = 0;
    withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        const tagPOINT pt = coords(p);
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 0;
        D2UnitStrc* m = D2Game::Monster::Create::SpawnMonsterAtRoomPos(pGame, room, pt.x + dx, pt.y + dy, (uint32_t)classId, 1, 8, 0);
        if (m) guid = m->nUnitGUID;
        return 1;
    });
    return guid;
}

extern "C" void bot_dump_levels(const char* g, const char* c) {
    withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* r = D2Common::Units::UnitGetRoom(p);
        if (!r || !r->pRoomEx) return 0;
        for (D2DrlgLevelStrc* l = r->pRoomEx->pLevel; l; l = l->pLevelNext) {
            const auto& rc = l->sCoordinatesAndSize;
            fprintf(stderr, "[levels] id=%d pos=(%d,%d) size=(%d,%d) warps=%d", (int)l->eD2LevelId, rc.WorldPosition.x, rc.WorldPosition.y,
                    rc.WorldSize.x, rc.WorldSize.y, l->sWarpCoordinates.nEntriesCount);
            for (int i = 0; i < warpCount(l); i++) fprintf(stderr, " (%d,%d)", l->sWarpCoordinates.anX[i], l->sWarpCoordinates.anY[i]);
            fputc('\n', stderr);
        }
        return 1;
    });
}

extern "C" void bot_dump_state(const char* g, const char* c) {
    BotStats s;
    if (bot_stats(g, c, &s))
        fprintf(stderr, "[state] stats mana=%d/%d gold=%d bank=%d statpts=%d skillpts=%d str=%d dex=%d vit=%d ene=%d minDur=%d%%\n", s.mana,
                s.maxmana, s.gold, s.goldBank, s.statPoints, s.skillPoints, s.str, s.dex, s.vit, s.ene, s.minDurPct);
    BotItem it[64];
    const int ni = bot_items(g, c, it, 64);
    for (int i = 0; i < ni; i++)
        fprintf(stderr, "[state] item id=%u code=%s kind=%d tier=%d loc=%d cell=(%d,%d) body=%d qty=%d dur=%d%%\n", it[i].id, it[i].code,
                it[i].kind, it[i].tier, it[i].loc, it[i].x, it[i].y, it[i].bodyLoc, it[i].qty, it[i].durPct);
    BotSkill sk[64];
    const int nk = bot_skills(g, c, sk, 64);
    for (int i = 0; i < nk; i++) fprintf(stderr, "[state] skill id=%d level=%d bonus=%d\n", sk[i].id, sk[i].level, sk[i].bonus);
    BotMonster ms[16];
    const int nm = bot_monsters(g, c, 400, ms, 16);
    for (int i = 0; i < nm; i++) {
        BotMonsterInfo mi;
        char name[64];
        if (!bot_monster_name(ms[i].type, name, sizeof name)) snprintf(name, sizeof name, "?");
        if (bot_monster_info(g, c, ms[i].id, &mi))
            fprintf(stderr, "[state] monster id=%u class=%d name=\"%s\" align=%d level=%d special=%d unique=%d support=%d never=%d fly=%d npc=%d physImm=%d\n",
                    ms[i].id, mi.classId, name, mi.alignment, mi.level, mi.special, mi.unique, mi.supportCaster, mi.neverCount, mi.flying,
                    mi.npc, mi.physImmune);
    }
}

// ---- World changes ---------------------------------------------------------------------------

// The Teleport skill's own call: RelocateUnit with no room (it looks the room up from the
// coordinates) and no free-space search (D2Game/Skills/SkillSor.cpp:944).
extern "C" int bot_teleport(const char* g, const char* c, int x, int y) {
    if (x < 0 || y < 0) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        return D2Game::UNIT::SUnit::RelocateUnit(pGame, p, nullptr, (uint32_t)x, (uint32_t)y, 0, 0) ? 1 : 0;
    });
}

// The waypoint's own call (OBJMODE TakeWaypoint, D2Game/Objects/ObjectsMode.cpp:2949): InitLevel with the
// spawn mask 0xd for a town and 0 otherwise. Within an act it relocates the player to the level's entry
// point (D2Game/Game/Level.cpp:507-513); for another act it starts an act warp that needs the client to
// answer, so this function refuses it.
extern "C" int bot_warp_to_level(const char* g, const char* c, int levelId) {
    const int act = bot_level_act(levelId);
    if (act < 0) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room || bot_level_act((int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(room)) != act) return 0;
        D2Game::GAME::Level::InitLevel(pGame, p, (eD2LevelId)levelId, bot_level_is_town(levelId) ? 0xd : 0);
        room = D2Common::Units::UnitGetRoom(p);
        return room && (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(room) == levelId ? 1 : 0;
    });
}

// SpawnUnitByType is the call the engine makes for every preset object (D2Game/Unit/SUnit.cpp:2362). Rows
// from 0x23d (573) are not plain objects: 0x23d returns nothing and the rows above it are random-object
// generators (shrines, chests, portals) that choose their own class.
extern "C" uint32_t bot_spawn_object(const char* g, const char* c, int classId, int dx, int dy) {
    if (classId < 1 || classId >= 0x23d) return 0;
    uint32_t guid = 0;
    withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        const tagPOINT pt = coords(p);
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room || pt.x + dx < 0 || pt.y + dy < 0) return 0;
        D2UnitStrc* o = D2Game::UNIT::SUnit::SpawnUnitByType(pGame, room, UNIT_OBJECT, classId, pt.x + dx, pt.y + dy, 0, 0);
        if (o) guid = o->nUnitGUID;
        return 1;
    });
    return guid;
}

namespace {
// Unspawns a unit of the given type found near the player. As the engine does when it deletes an object
// (D2Game/Objects/ObjectsMode.cpp:2790-2794): note the deletion in the room for clients that arrive later,
// then RemoveObjects, which tells the connected clients and frees the unit (D2Game/Game/Server.cpp:1678).
int removeUnit(const char* g, const char* c, int unitType, uint32_t guid) {
    return withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitStrc* found = nullptr;
        forEachUnitNear(p, unitType, [&](D2UnitStrc* u) {
            if (u->nUnitGUID != guid) return true;
            found = u;
            return false;
        });
        if (!found) return 0;
        if (D2RoomStrc* room = D2Common::Units::UnitGetRoom(found)) D2Common::DUNGEON::Dungeon::AllocDrlgDelete(room, (eD2UnitType)unitType, (int32_t)guid);
        GS::RemoveObjects(found, pGame);
        return 1;
    });
}
}  // namespace

extern "C" int bot_remove_object(const char* g, const char* c, uint32_t guid) { return removeUnit(g, c, kUnitObject, guid); }
extern "C" int bot_remove_monster(const char* g, const char* c, uint32_t guid) { return removeUnit(g, c, kUnitMonster, guid); }

// Life and mana stats are fixed point with 8 fractional bits, as in the shrine refill code
// (D2Game/Objects/ObjectsMode.cpp:2974-2978).
extern "C" int bot_set_vitals(const char* g, const char* c, int life, int mana) {
    if (life < -1 || mana < -1) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        if (life >= 0) {
            const int maxLife = wholePoints(stat(p, kStatMaxLife));
            D2Common::Stats::StatsEx::SetUnitStat(p, (eD2UnitStat)kStatLife, (life < 1 ? 1 : life > maxLife ? maxLife : life) << 8, 0);
        }
        if (mana >= 0) {
            const int maxMana = wholePoints(stat(p, kStatMaxMana));
            D2Common::Stats::StatsEx::SetUnitStat(p, (eD2UnitStat)kStatMana, (mana > maxMana ? maxMana : mana) << 8, 0);
        }
        return 1;
    });
}

// RewardItemToDrop, as OBJOP_SpawnRewardItem calls it (D2Game/Objects/ObjectsMode.cpp:2258): picks a
// spot next to the unit, rolls the base item by the unit's level and creates it on the ground (mode 3).
extern "C" uint32_t bot_drop_item(const char* g, const char* c, int quality) {
    if (quality < 1 || quality > 8) return 0;
    uint32_t guid = 0;
    withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        // The roll often gives a gold pile, which is not an item for the bags: remove it and roll again.
        for (int attempt = 0; attempt < 30 && !guid; attempt++) {
            int32_t level = 0;
            D2UnitStrc* it = D2Game::ITEMS::Items::Drop::RewardItemToDrop(pGame, p, (eD2ItemQuality)quality, &level, nullptr, -1, 0);
            if (!it) break;
            char code[5];
            int q = 0;
            itemCodeAndQuality(it, code, &q);
            if (strcmp(code, "gld") != 0) {
                guid = it->nUnitGUID;
                break;
            }
            if (D2RoomStrc* room = D2Common::Units::UnitGetRoom(it))
                D2Common::DUNGEON::Dungeon::AllocDrlgDelete(room, (eD2UnitType)kUnitItem, (int32_t)it->nUnitGUID);
            GS::RemoveObjects(it, pGame);
        }
        return 1;
    });
    return guid;
}

// The engine's item-by-code drop (D2Game/Skills/SkillsServer.cpp DropItemByCode, used by Find Potion): the code
// becomes a class id (ItemsConvertItemCodeToItemClassId, -1 for an unknown code), the item is created at the
// nearest free floor cell next to the player, at the player's level.
extern "C" uint32_t bot_drop_item_code(const char* g, const char* c, const char* code, int quality) {
    const size_t len = code ? strlen(code) : 0;
    if (len < 1 || len > 4 || quality < 1 || quality > 8) return 0;
    char tag[4] = {' ', ' ', ' ', ' '};
    memcpy(tag, code, len);
    uint32_t packed = 0;
    memcpy(&packed, tag, 4);
    uint32_t guid = 0;
    withPlayer(g, c, 0, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        if (D2UnitStrc* it = D2Game::SKILLS::SkillsServer::DropItemByCode(pGame, p, packed, (eD2ItemQuality)quality)) guid = it->nUnitGUID;
        return 1;
    });
    return guid;
}

extern "C" int bot_set_stat(const char* g, const char* c, int statId, int value) {
    if (statId < 0 || statId > 511) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2Common::Stats::StatsEx::SetUnitStat(p, (eD2UnitStat)statId, value, 0);
        return 1;
    });
}

extern "C" int bot_remove_ground_item(const char* g, const char* c, uint32_t guid) { return removeUnit(g, c, kUnitItem, guid); }

extern "C" int bot_set_gold(const char* g, const char* c, int gold) {
    if (gold < 0 || gold > 990000) return 0;
    return withPlayer(g, c, 0, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2Common::Stats::StatsEx::SetUnitStat(p, (eD2UnitStat)kStatGold, gold, 0);
        return 1;
    });
}

extern "C" BotStatus bot_last_error(void) { return g_status; }
void bot_set_status(BotStatus s) { g_status = s; }  // for bot_map.cpp
