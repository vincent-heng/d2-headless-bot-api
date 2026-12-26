// Town, gear, mercenary, crafting and death reads of the bot API (declared in bot_api.h), plus the extra fields of
// BotItem, BotGroundItem, BotMonster, BotMonsterInfo and BotStats, filled by the bot_ext_* hooks that bot_api.cpp calls.
// Compiled with the engine flags like bot_api.cpp. Facts and sources: docs/API_NOTES.md.
#include <cstdint>
#include <vector>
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
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Items/Items.inline.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Waypoints.h"
#include "Source/D2Common/Merc.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/Unit/sunitproxy.h"
#include "Source/D2Game/Unit/SUNITNPC.h"
#include "Source/D2Game/Unit/SUNITNPC.inline.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Game/Unit/Party.h"
#include "bot_api.h"

namespace D2Common::Skills {
int __stdcall IsSelectableCorpse(struct D2UnitStrc* pUnit);                                   // Skills/Skills.h
uint32_t __stdcall D2CheckIfCorpseIsConsumable(struct D2UnitStrc* pUnit, int32_t bCheckDead);
uint32_t __stdcall IsCorpseValidForRevive(struct D2UnitStrc* pUnit);
}
namespace D2Common::DATATBLS::ItemStats {
BOOL __stdcall StatsGetState(struct D2UnitStrc* pUnit, eD2States eState);                     // DataTbls/ItemStats.h:30
}
namespace D2Common::Units::Missile {                                                          // Units/Missile.h
int32_t __stdcall GetLevel(struct D2UnitStrc* pUnit);
eD2Skills __stdcall GetSkillId(struct D2UnitStrc* pUnit);
}
namespace D2Common::Units {
struct D2ShrinesTxt* __stdcall GetShrineTxtRecordFromObject(struct D2UnitStrc* pUnit);        // Units/Units.h:91
void __stdcall GetCoords(struct D2UnitStrc* pUnit, POINT* pPoint);
struct D2RoomStrc* __stdcall UnitGetRoom(struct D2UnitStrc* pUnit);
}
namespace GS = D2Game::GAME::Server;
void botItemName(D2UnitStrc* it, char out[64]);   // bot_api.cpp

namespace {
BotStatus g_status = BOT_OK;  // server thread only, like every perception call

// Finds and locks a game by name, setting g_status on failure. Unlock with GS::Unlock.
::SGAMEDATA* lockGame(const char* gameName) {
    char name[32];
    strncpy(name, gameName, sizeof name - 1);
    name[sizeof name - 1] = 0;
    const uint32_t token = GS::QServerFindGameTokenByName(name);
    if (!token) { g_status = BOT_NO_GAME; return nullptr; }
    ::SGAMEDATA* pGame = GS::QServerFindAndLockGame(token);
    if (!pGame) { g_status = BOT_GAME_BUSY; return nullptr; }
    return pGame;
}

// Locks the game, finds the player's unit, runs fn(game, unit), unlocks. Sets g_status:
// OK when fn returned non-zero, NO_DATA when fn returned 0, else why the player was not reached.
template <class F> int withPlayer(const char* gameName, const char* charName, F fn) {
    ::SGAMEDATA* pGame = lockGame(gameName);
    if (!pGame) return 0;
    int r = 0;
    g_status = BOT_NO_PLAYER;
    for (D2ClientStrc* c = pGame->pClient; c; c = c->pNext)
        if (c->pPlayer && strcmp(c->szCharName, charName) == 0) { r = fn(pGame, c->pPlayer); g_status = r ? BOT_OK : BOT_NO_DATA; break; }
    GS::Unlock(pGame);
    return r;
}
// Full value of a stat, attached stat lists included (see bot_api.cpp); baseStat: the unit's own list only.
int stat(D2UnitStrc* u, uint32_t s) { return u ? D2Common::Stats::StatsEx::StatsGetCurrentStat(u, (eD2UnitStat)s, 0) : 0; }
int baseStat(D2UnitStrc* u, uint32_t s) { return D2Common::Stats::StatsEx::GetUnitStat(u, (eD2UnitStat)s, 0); }
}  // namespace
namespace D2Common::INVENTORY::Inventory { struct D2UnitStrc* __stdcall GetNextItem(struct D2UnitStrc* pUnit); struct D2UnitStrc* __stdcall GetFirstItem(struct D2InventoryStrc* pInventory); }
namespace D2Common::ITEMS::Items { uint32_t __stdcall GetItemsTxtCode(struct D2UnitStrc* pUnit); }
namespace D2Common::Stats::StatsEx { int __stdcall GetBaseStatValue(struct D2StatListExStrc* pStatList, eD2UnitStat eUnitStat, uint32_t nLayer); }

namespace {
// Static path of an item: D2UnitStrc::pPath.pStaticPath -> D2StaticPathStrc {pRoom, nScreenX, nScreenY, nPosX, nPosY}
// (D2Common.h:7680-7685; local mirror because D2Common.h cannot be included here; pointers are 8 bytes on this build).
struct StaticPathMirror { void* pRoom; int nScreenX, nScreenY, nPosX, nPosY; };
void itemCell(D2UnitStrc* it, int* x, int* y) {
    const StaticPathMirror* sp = (const StaticPathMirror*)it->pPath.pStaticPath;
    *x = sp ? sp->nPosX : 0;
    *y = sp ? sp->nPosY : 0;
}
void itemSize(D2UnitStrc* it, int* w, int* h) {
    uint8_t iw = 1, ih = 1;
    D2Common::ITEMS::Items::ITEM_GetItemsTxt_nWidthAndHeightInline(it, &iw, &ih);
    *w = iw ? iw : 1; *h = ih ? ih : 1;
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
// Support casters (shamans): class ids from d2_enums.h:3895-3899, 4084-4085, 4398-4400. Blood Raven id is not in the enum, see docs/API_NOTES.md.
bool isSupportCaster(int id) {
    switch (id) { case 58: case 59: case 60: case 61: case 62: case 278: case 279: case 645: case 646: case 647: return true; }
    return false;
}
}  // namespace

// equip-related reads of one item (slot, size, damage, defence, requirements). Table: D2ItemsTxt (Items.h), line by class id.
namespace D2Common::ITEMS::Items {
void __stdcall GetTxtItemTypesBodyLoc1andBodyLoc2(struct D2UnitStrc* pUnit, eD2BodyLoc* nBodyLoc1, eD2BodyLoc* nBodyLoc2);
int __stdcall GetItemQuality(struct D2UnitStrc* pUnit);
uint32_t __stdcall GetRequiredLevel(struct D2UnitStrc* pUnit, struct D2UnitStrc* pUnit2);
uint32_t __stdcall ITEMSIsA(struct D2UnitStrc* pUnit, eD2ItemTypes eItemType);
BOOL __stdcall CheckEquipRequirements(struct D2UnitStrc* pUnit, struct D2UnitStrc* pCharUnit, int32_t bIncludeSocketedStats, int* pnStrength, int* pnDexterity, int* pnLevel);
int __stdcall GetItemDataD2ItemFlag(struct D2UnitStrc* pUnit);
}
namespace {
int statL(D2UnitStrc* u, uint32_t s, uint32_t layer) { return D2Common::Stats::StatsEx::StatsGetCurrentStat(u, (eD2UnitStat)s, (uint16_t)layer); }
// magic properties (stat ids in bot_api.h). Class skills use the class id as layer, skill trees tab + 8 * class (D2Skills.cpp GetSkillLevel in D2MOO).
void affixInfo(D2UnitStrc* p, D2UnitStrc* it, BotItem* b) {
    const uint32_t cls = (uint32_t)p->nClassId;
    BotAffix& a = b->af;
    a.tab = -1;
    // What the player cannot read yet: the properties of an unidentified item stay unknown.
    if (!b->identified && b->quality >= 4) return;
    a.allSkills = stat(it, 127); a.classSkills = statL(it, 83, cls);
    for (uint32_t t = 0; t < 3; t++) { const int v = statL(it, 188, t + 8 * cls); if (v > a.tabSkills) { a.tabSkills = v; a.tab = (int)t; } }
    a.fcr = stat(it, 105); a.ias = stat(it, 93); a.frw = stat(it, 96); a.fhr = stat(it, 99); a.fbr = stat(it, 102);
    a.life = stat(it, 7) >> 8; a.mana = stat(it, 9) >> 8;   // maxhp, maxmana on items are stored scaled like the unit stats
    a.resFire = stat(it, 39); a.resLight = stat(it, 41); a.resCold = stat(it, 43); a.resPois = stat(it, 45);
    a.mf = stat(it, 80); a.gf = stat(it, 79);
    a.str = stat(it, 0); a.ene = stat(it, 1); a.dex = stat(it, 2); a.vit = stat(it, 3);
    a.lifeLeech = stat(it, 60); a.manaLeech = stat(it, 62); a.crushing = stat(it, 136); a.deadly = stat(it, 141); a.block = stat(it, 20);
    const int level = stat(p, 12);
    a.life += stat(it, 216) * level / 2048; a.mana += stat(it, 217) * level / 2048;   // item_hp_perlevel, item_mana_perlevel
    a.toHit = stat(it, 19); a.openWounds = stat(it, 135); a.hpRegen = stat(it, 74); a.manaRegen = stat(it, 27);
    a.damageReducePct = stat(it, 36); a.magicResist = stat(it, 37); a.damageReduce = stat(it, 34); a.magicReduce = stat(it, 35);
    a.cannotBeFrozen = stat(it, 153); a.ignoreDefence = stat(it, 115); a.replenishQty = stat(it, 253);
    a.eleDmg = stat(it, 48) + stat(it, 49) + stat(it, 50) + stat(it, 51) + stat(it, 52) + stat(it, 53) + stat(it, 54) + stat(it, 55)
             + stat(it, 57) * 25 / 256;                       // fire, lightning, magic, cold minimum plus maximum; poison per second
    // Class skill ids (Skills.txt): Amazon 6..35, Sorceress 36..65, Necromancer 66..95, Paladin 96..125, Barbarian 126..155,
    // Druid 221..250, Assassin 251..280.
    static const uint32_t kFirst[7] = {6, 36, 66, 96, 126, 221, 251};
    a.nSkills = 0;
    if (cls < 7)
        for (uint32_t s = kFirst[cls]; s < kFirst[cls] + 30 && a.nSkills < BOT_AFFIX_SKILLS; s++)
            if (const int v = statL(it, 107, s)) { a.skillId[a.nSkills] = (int)s; a.skillLvl[a.nSkills] = v; a.nSkills++; }
}
// The item-type rule of PlrMsg.cpp Rcv0x61 (what a hired mercenary may wear) plus the requirement check against the mercenary.
// Item type rows (ItemTypes.txt, D2C_ItemTypes order): 2 shield, 3 armour, 27 bow, 28 axe, 30 sword, 33 spear, 34 polearm, 37 helm, 71 primal helm;
// monster classes (MonStats.txt): 271 Rogue Scout, 338 Desert Mercenary, 359 Iron Wolf, 561 Barbarian (axe), 562 Barbarian (sword).
int mercCanWear(D2UnitStrc* merc, D2UnitStrc* it, const D2ItemsTxt* t) {
    namespace I = D2Common::ITEMS::Items;
    if (!merc) return 0;
    auto isA = [&](int type) { return I::ITEMSIsA(it, (eD2ItemTypes)type) != 0; };
    bool ok = isA(3) || isA(37);
    switch (merc->nClassId) {
    case 271: ok = ok || isA(27); break;
    case 338: ok = ok || isA(33) || isA(34); break;
    case 359: ok = ok || isA(2) || (isA(30) && !t->b2Handed); break;
    case 561: ok = ok || (isA(28) && !t->b2Handed) || isA(71); break;
    case 562: ok = ok || isA(30) || isA(71); break;
    default: break;
    }
    return ok && I::CheckEquipRequirements(it, merc, 0, nullptr, nullptr, nullptr) ? 1 : 0;
}
void equipInfo(D2UnitStrc* p, D2UnitStrc* it, BotItem* b, D2UnitStrc* merc = nullptr) {
    namespace I = D2Common::ITEMS::Items;
    const D2ItemsTxt* t = D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)it->nClassId);
    if (!t) return;
    b->quality = I::GetItemQuality(it);
    { const uint32_t fl = (uint32_t)I::GetItemDataD2ItemFlag(it); b->identified = (fl & 0x10) != 0; b->ethereal = (fl & 0x400000) != 0; b->runeword = (fl & 0x4000000) != 0; }
    b->sockets = stat(it, 194);                              // item_numsockets
    affixInfo(p, it, b);
    b->mercOk = mercCanWear(merc, it, t);
    b->w = t->bInvWidth; b->h = t->bInvHeight;
    b->twoHanded = t->b2Handed ? 1 : 0;
    const bool known = b->identified || b->quality < 4;
    auto seen = [&](uint32_t s) { return known ? stat(it, s) : baseStat(it, s); };
    if (known) {
        D2StatStrc ch[4];                                     // item_charged_skill: skill and level in the layer, full and left in the value
        if (D2Common::Stats::StatsEx::GetItemStatBonusValues(it, 204, ch, 4) > 0) {
            const int layer = (uint16_t)ch[0].uKey.sKey.wSubIndex;
            b->chargeSkill = layer >> 6; b->chargeLevel = layer & 63; b->charges = ch[0].nStatValue & 0xff; b->chargesMax = (ch[0].nStatValue >> 8) & 0xff;
        }
    }
    b->defence = seen(31);                                    // armorclass
    b->edPct = known ? stat(it, 17) : 0;                                  // item_maxdamage_percent
    // As the item asks for it: an ethereal one 10 less, then "Requirements -60%" (item_req_percent), which nobody sees before it is identified.
    const auto req = [&](int base) {
        if (base <= 0) return 0;
        if (b->ethereal) base -= 10;
        const int r = base + base * (known ? stat(it, 91) : 0) / 100;
        return r > 0 ? r : 0;
    };
    b->reqStr = req(t->nReqStr); b->reqDex = req(t->wReqDex);
    b->reqLvl = (int)I::GetRequiredLevel(it, p);
    b->reqOk = I::CheckEquipRequirements(it, p, 0, nullptr, nullptr, nullptr) ? 1 : 0;
    // Slot: body location of the item type. Weapons, shields and quivers all list right then left arm, so tell them apart by item type
    // (ItemTypes.txt rows, checked live: 51 any shield, 46 melee weapon, 47 missile weapon, 48 thrown weapon; 68 orb (ITEMTYPE_Orb), a Sorceress
    // weapon that is not a melee weapon in ItemTypes.txt).
    eD2BodyLoc l1 = (eD2BodyLoc)0, l2 = (eD2BodyLoc)0;
    I::GetTxtItemTypesBodyLoc1andBodyLoc2(it, &l1, &l2);
    auto isA = [&](int type) { return I::ITEMSIsA(it, (eD2ItemTypes)type) != 0; };
    if ((int)l1 == 4 && (int)l2 == 5) {
        if (isA(51)) b->slot = 5;                                              // any shield: the Paladin's own and Necromancer heads are no "shield" (2)
        else if (isA(27) || isA(35)) { b->slot = 4; b->wclass = isA(27) ? BOT_WEAPON_BOW : BOT_WEAPON_CROSSBOW; }
        else if (isA(48) || t->nMaxMisDam) { b->slot = 4; b->wclass = BOT_WEAPON_THROWN; }          // javelins, throwing knives and axes
        else if (isA(46) && !isA(47)) b->slot = 4;                                                // melee weapon
        else if (isA(68)) b->slot = 4;                                                            // orb
    } else if ((int)l1 == 6 && (int)l2 == 7) {
        b->slot = 6;                                                      // ring: right ring slot first, the policy picks the hand
    } else if ((int)l1 == (int)l2 && (int)l1 >= 1 && (int)l1 <= 10) {
        b->slot = (int)l1;                                                // head, neck, torso, belt, feet, gloves
    }
    if (b->slot == 4) {
        const bool two = t->b2Handed && t->n2HandMaxDam;
        int mn = seen(two ? 23 : 21), mx = seen(two ? 24 : 22);   // (secondary_)mindamage, (secondary_)maxdamage
        if (mx <= 0) { mn = two ? t->n2HandMinDam : t->nMinDam; mx = two ? t->n2HandMaxDam : t->nMaxDam; }
        b->minDmg = mn; b->maxDmg = mx;
    }
}
}  // namespace

extern "C" int bot_quest_state(const char* g, const char* c, int questId, int state) {
    int out = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
        if (!pd || pGame->nDifficulty > 2 || !pd->pQuestRecord[pGame->nDifficulty]) return 0;
        out = D2Common::QuestRecord::GetQuestState(pd->pQuestRecord[pGame->nDifficulty], (eD2Quests)questId, (eD2QuestState)state) ? 1 : 0;
        return 1;
    });
    return out;
}

// The true tomb of Tal Rasha, told to the client with the quest log (packet 0x50) once Horazon's journal was read (quest 12): same test as
// QUESTS.cpp, which shows its symbol to the player. Level id 66 to 72, 0 while the player cannot know it, -1 on error.
extern "C" int bot_true_tomb(const char* g, const char* c) {
    int out = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
        if (!pd || pGame->nDifficulty > 2 || !pd->pQuestRecord[pGame->nDifficulty]) return 0;
        const auto quest = [&](int state) { return D2Common::QuestRecord::GetQuestState(pd->pQuestRecord[pGame->nDifficulty], QUEST_TheArcaneSanctuary, (eD2QuestState)state) != 0; };
        out = (quest(0) || quest(13)) && pGame->pAct[1] ? (int)D2Common::DUNGEON::Dungeon::GetHoradricStaffTombLevelId(pGame->pAct[1]) : 0;
        return 1;
    });
    return out;
}

// Waypoint number activated for the player in the current difficulty: D2Common::Waypoints::CheckWaypoint on pWaypoint[difficulty] (Unit.h:242, Waypoints.h:30); the server uses the same test when it handles 0x49. 0/1, -1 on error.
extern "C" int bot_waypoint_active(const char* g, const char* c, int waypointNo) {
    int out = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
        if (!pd || pGame->nDifficulty > 2 || !pd->pWaypoint[pGame->nDifficulty] || waypointNo < 0 || waypointNo > 38) return 0;
        out = D2Common::Waypoints::CheckWaypoint(pd->pWaypoint[pGame->nDifficulty], (uint16_t)waypointNo) ? 1 : 0;
        return 1;
    });
    return out;
}

// Game difficulty (SGAMEDATA::nDifficulty: 0 Normal, 1 Nightmare, 2 Hell).
extern "C" int bot_difficulty(const char* g, const char* c) {
    int out = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) { out = (int)pGame->nDifficulty; return 1; });
    return out;
}

// Raw resistances: GetUnitStat on STAT_FIRERESIST 39, STAT_COLDRESIST 43, STAT_LIGHTRESIST 41, STAT_POISONRESIST 45
// (ItemStatCost.txt rows). The difficulty penalty is not a stat: the damage code subtracts it, so these are the raw values.
extern "C" int bot_self_resists(const char* g, const char* c, int out[4]) {
    if (!out) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        out[0] = stat(p, 39); out[1] = stat(p, 43); out[2] = stat(p, 41); out[3] = stat(p, 45);
        return 1;
    });
}

extern "C" int bot_self_stats(const char* g, const char* c, const int* ids, int n, int* out) {
    if (!ids || !out || n <= 0) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        for (int i = 0; i < n; i++) out[i] = ids[i] >= 0 && ids[i] < 512 ? stat(p, (uint32_t)ids[i]) : 0;
        return 1;
    }) ? n : 0;
}

// Warp units (unit type 5: tiles and stairs, the targets of packet 0x13 with unit type 5) in the active rooms around the player.
extern "C" int bot_warp_units(const char* g, const char* c, int maxDist, BotObject* out, int cap) {
    int n = 0;
    int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        tagPOINT me = {};
        D2Common::Units::GetCoords(p, &me);
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 5) continue;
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


// The link of the warp's own room tile, as DRLGWARP_GetWarpDestinationRoom follows it (DrlgRoom.cpp), without loading the far room.
extern "C" int bot_warp_dest(const char* g, const char* c, uint32_t warpId) {
    int out = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 5 || u->nUnitGUID != warpId || !r->pRoomEx) continue;
                for (D2DrlgRoomExRoomTileNodeStrc* t = r->pRoomEx->pRoomTileNodes; t; t = t->pRoomTileNext)
                    if (t->pLvlWarpTxt && (int)t->pLvlWarpTxt->Id == (int)u->nClassId) {
                        if (t->pRoomEx && t->pRoomEx->pLevel) out = (int)t->pRoomEx->pLevel->eD2LevelId;
                        return 1;
                    }
                return 1;
            }
        }
        return 1;
    });
    return ok ? out : -1;
}

extern "C" long long bot_interacted_npc(const char* g, const char* c) {
    long long r = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitStrc* npc = D2Game::UNIT::SUnit::GetInteractedNpc(pGame, p);
        r = npc ? (long long)npc->nUnitGUID : 0;
        return 1;
    });
    return r;
}

// Items on the ground: same room walk as bot_objects, unit type 4 (D2UnitStrc.h), item mode 3 = on the ground (eD2ItemModes).
extern "C" int bot_store_items(const char* g, const char* c, uint32_t npcGuid, BotStoreItem* out, int cap) {
    int n = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
        if (!room || !pd || pGame->nDifficulty > 2) return 0;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 1 || u->nUnitGUID != npcGuid) continue;
                n = 0;
                for (D2UnitStrc* it = u->pInventory ? D2Common::INVENTORY::Inventory::GetFirstItem(u->pInventory) : nullptr; it && n < cap; it = D2Common::INVENTORY::Inventory::GetNextItem(it)) {
                    if (it->eUnitType != 4 || it->eAnimMode.eItemMode != 0) continue;   // stored (container) items only
                    BotStoreItem& o = out[n++];
                    memset(&o, 0, sizeof o);
                    o.id = it->nUnitGUID;
                    const uint32_t code = D2Common::ITEMS::Items::GetItemsTxtCode(it);
                    memcpy(o.code, &code, 4);
                    for (int k = 3; k >= 0 && o.code[k] == ' '; k--) o.code[k] = 0;
                    classify(o.code, &o.kind, &o.tier);
                    equipInfo(p, it, &o.gear);
                    memcpy(o.gear.code, o.code, sizeof o.gear.code);
                    o.gear.durPct = durPct(it);
                    o.gear.qty = 1;
                    o.qty = stat(it, 70); if (o.qty < 1) o.qty = 1;
                    o.price = D2Common::ITEMS::Items::CalcTransactionCostThunk(p, it, pGame->nDifficulty, pd->pQuestRecord[pGame->nDifficulty], (int)u->nClassId, 0);
                }
                return 1;
            }
        }
        return 0;
    });
    return n;
}

// the player's own corpse. After a death the corpse is another player unit (type 0) in the dead modes (0 death, 17 dead), distinct from our own unit.
extern "C" int bot_player_corpse(const char* g, const char* c, BotCorpse* o) {
    int found = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList && !found; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u; u = u->pRoomNext) {
                if (u->eUnitType != 0 || u->nUnitGUID == p->nUnitGUID) continue;
                const int mode = (int)u->eAnimMode.ePlayerMode;
                if (mode != 0 && mode != 17) continue;
                tagPOINT pt = {};
                D2Common::Units::GetCoords(u, &pt);
                *o = BotCorpse{u->nUnitGUID, pt.x, pt.y};
                found = 1;
                break;
            }
        }
        return 1;
    });
    return ok ? found : -1;
}

// ---- mercenary reads. Pet list of the player (PlayerPets.h GetUnitPetByTypeId, pet type 7 = hireable, dead
// ones included) and the hire roster of the NPC (D2GameNpcStrc::pHirelingSlots, filled when the NPC is first talked to).
extern "C" int bot_merc(const char* g, const char* c, BotMerc* o) {
    return withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        memset(o, 0, sizeof *o);
        D2UnitStrc* m = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, p, PETTYPE_hireable, 1);
        if (!m) return 1;
        o->has = 1;
        o->id = m->nUnitGUID; o->classId = m->nClassId; o->level = stat(m, 12);
        o->life = stat(m, 6) >> 8; o->maxlife = stat(m, 7) >> 8;
        const int mode = (int)m->eAnimMode.eMonsterMode;
        o->mode = mode;
        o->alive = !(m->eUnitFlags & UNITFLAG_ISDEAD) && o->life > 0 && mode != 0 && mode != 12;
        if (!o->alive) o->life = 0;
        if (D2PetDataStrc* pd = D2Game::PLAYER::PlayerPets::GetPlayersPetData(p, (int32_t)m->nUnitGUID)) { o->nameId = pd->nNameId; o->hirelingId = pd->nType; }
        o->reviveCost = (int)D2Common::Merc::GetReviveCost(m);
        tagPOINT pt = {};
        D2Common::Units::GetCoords(m, &pt);
        o->x = pt.x; o->y = pt.y;
        return 1;
    }) ? 1 : -1;
}

// items the hired mercenary wears (its inventory; the mercenary may be dead, its items stay). Same fields as bot_items.
extern "C" int bot_merc_items(const char* g, const char* c, BotItem* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitStrc* m = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, p, PETTYPE_hireable, 1);
        if (!m || !m->pInventory) return 1;
        for (D2UnitStrc* it = D2Common::INVENTORY::Inventory::GetFirstItem(m->pInventory); it && n < cap; it = D2Common::INVENTORY::Inventory::GetNextItem(it)) {
            if (it->eAnimMode.eItemMode != 1) continue;   // worn only
            BotItem& b = out[n++];
            memset(&b, 0, sizeof b);
            b.id = it->nUnitGUID;
            const uint32_t code = D2Common::ITEMS::Items::GetItemsTxtCode(it);
            memcpy(b.code, &code, 4);
            for (int i = 3; i >= 0 && b.code[i] == ' '; i--) b.code[i] = 0;
            classify(b.code, &b.kind, &b.tier);
            b.loc = BIL_EQUIPPED; b.qty = 1;
            if (it->pUnitData.pUnitDataItem) b.bodyLoc = (int)it->pUnitData.pUnitDataItem->eBodyLoc;
            b.durPct = durPct(it);
            botItemName(it, b.name);
            equipInfo(p, it, &b);
        }
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_merc_offers(const char* g, const char* c, uint32_t npcGuid, BotMercOffer* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitStrc* npc = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, npcGuid);
        if (!npc) return 0;
        int idx = 0;
        D2GameNpcStrc* rec = D2Game::UNIT::sunitproxy::GetGameNpcByUnit(pGame, npc, &idx);
        if (!rec || !rec->sTrade.bHirelingsInitialized || !rec->pHirelingSlots) return 1;   // roster not built yet: no offers
        int first = 0, last = 0, cls = 0;
        const int32_t count = D2Game::UNIT::SUNITNPC::GetHirelingNamesAndSizeInline(pGame, (int32_t)npc->nClassId, &first, &last, &cls);
        if (count <= 0) return 0;
        for (int i = 0; i < count && n < cap; i++) {
            const D2MercForHire& s = rec->pHirelingSlots[i];
            if (!s.field5_0xc || s.bActive || s.nNameStringId != first + i) continue;   // not offered, hired, or an unset slot
            D2HirelingHireData d = {};
            const int act = D2Common::Merc::GetMercAct(pGame->bExpansion, 0, s.nNameStringId);
            if (!D2Common::Merc::RollMercStats(pGame->bExpansion, p, s.nSeed, act, pGame->nDifficulty, &d)) continue;
            out[n++] = BotMercOffer{s.nNameStringId, d.nCost, d.nId, d.nLevel, cls};
        }
        return 1;
    });
    return ok ? n : -1;
}

// ---- crafting reads (Items.h D2UnitDataItemStrc, ItemTbls.h Runes.txt, Txt/Cube.h CubeMain.txt) ----
#include "Source/D2Common/Txt/Cube.h"
namespace {
void codeToStr(int dw, char out[5]) {
    memcpy(out, &dw, 4);
    out[4] = 0;
    for (int i = 3; i >= 0 && out[i] == ' '; i--) out[i] = 0;
}
// Runes.txt row i, or null past the end. GetRunewordTxtRecord halts the process for index 0 and past the end (ItemTbls.cpp:
// nRunewordId > 0 && < nSize): a Paladin with runes and socketed gear crashed the server at every town visit. The table is read
// directly instead.
const D2RunesTxt* runeRow(int i) {
    const D2RunesTxtTableStrc* tbl = D2Common::DATATBLS::ItemTbls::GetRuneTableSize();
    if (!tbl || !tbl->pTable || i < 0 || i >= tbl->nSize) return nullptr;
    return tbl->pTable + i;
}
// Rune rows list at most 6 item types and 3 excluded types. These are the types a base can be tested against.
const std::vector<int>& runewordTypes() {
    static std::vector<int> v;
    if (!v.empty()) return v;
    for (int i = 0; i < 512; i++) {
        const D2RunesTxt* r = runeRow(i);
        if (!r) break;
        const short t[9] = {r->itype1, r->itype2, r->itype3, r->itype4, r->itype5, r->itype6, r->etype1, r->etype2, r->etype3};
        for (short x : t) {
            if (x <= 0) continue;
            bool have = false;
            for (int y : v) have |= y == x;
            if (!have) v.push_back(x);
        }
    }
    return v;
}
}  // namespace

// The crafting facts of one item, appended to `out`. A unit that is no item adds nothing.
static void itemExtra(D2UnitStrc* it, BotItemExtra* out, int& n) {
    namespace I = D2Common::ITEMS::Items;
    namespace Inv = D2Common::INVENTORY::Inventory;
    if (it->eUnitType != 4 || !it->pUnitData.pUnitDataItem) return;
    const D2UnitDataItemStrc* d = it->pUnitData.pUnitDataItem;
    BotItemExtra& b = out[n++];
    memset(&b, 0, sizeof b);
    b.id = it->nUnitGUID;
    b.page = d->ePage;
    b.quality = I::GetItemQuality(it);
    b.ilvl = d->nItemLevel;
    b.sockets = I::GetSocketsCount(it);
    b.identified = (d->dwItemFlags & 0x10) != 0;
    b.ethereal = (d->dwItemFlags & 0x400000) != 0;
    b.runeword = (d->dwItemFlags & 0x4000000) != 0;
    b.rwIndex = -1;
    b.typeId = (int)I::GetType((uint32_t)it->nClassId);
    for (int t : runewordTypes())
        if (b.ntypes < 24 && D2Common::DATATBLS::ItemTbls::CheckItemTypeRecursive(b.typeId, t)) b.types[b.ntypes++] = (uint16_t)t;
    if (it->pInventory) {
        for (D2UnitStrc* s = Inv::GetFirstItem(it->pInventory); s && b.filled < 6; s = Inv::GetNextItem(s)) {
            codeToStr((int)I::GetItemsTxtCode(s), b.gems[b.filled]);
            b.filled++;
        }
    }
    if (b.sockets > 0 && b.filled == b.sockets) {
        const D2RunesTxt* r = (const D2RunesTxt*)I::CalcRunewordByItem(it);
        const D2RunesTxt* r0 = runeRow(0);
        if (r && r0 && r >= r0) b.rwIndex = (int)(r - r0);
    }
}

extern "C" int bot_item_extras(const char* g, const char* c, BotItemExtra* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        namespace Inv = D2Common::INVENTORY::Inventory;
        auto fill = [&](D2UnitStrc* it) { itemExtra(it, out, n); };
        for (D2UnitStrc* it = p->pInventory ? Inv::GetFirstItem(p->pInventory) : nullptr; it && n < cap; it = Inv::GetNextItem(it)) fill(it);
        D2UnitStrc* cur = p->pInventory ? p->pInventory->pCursorItem : nullptr;
        if (cur && n < cap) { bool seen = false; for (int i = 0; i < n; i++) seen |= out[i].id == cur->nUnitGUID; if (!seen) fill(cur); }
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_unlock_server_runewords(void) {
    // The engine checks the mark when the last rune goes in (D2Game/Items/ItemMode.cpp, eGameType != GAMETYPE_SINGLEPLAYER).
    const D2RunesTxtTableStrc* tbl = D2Common::DATATBLS::ItemTbls::GetRuneTableSize();
    if (!tbl || !tbl->pTable) return -1;
    int n = 0;
    for (int i = 0; i < tbl->nSize; i++) {
        D2RunesTxt& r = tbl->pTable[i];
        if (!r.complete || !r.server) continue;
        r.server = 0;
        n++;
    }
    return n;
}

extern "C" int bot_unlock_ladder_recipes(void) {
    // The engine checks the mark when the cube transmutes (D2Game/Player/PlayerTrade.cpp).
    const int count = D2Common::Txt::Cube::GetRecipeCount();
    if (count <= 0) return -1;
    int n = 0;
    for (int i = 0; i < count; i++) {
        D2CubeMainTxt* r = D2Common::Txt::Cube::GetRecipeByIndex(i);
        if (!r || !r->nEnabled || !r->nLadder) continue;
        r->nLadder = 0;
        n++;
    }
    return n;
}

extern "C" int bot_merc_extras(const char* g, const char* c, BotItemExtra* out, int cap) {
    int n = 0;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        namespace Inv = D2Common::INVENTORY::Inventory;
        D2UnitStrc* m = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, p, PETTYPE_hireable, 1);
        if (!m || !m->pInventory) return 1;
        for (D2UnitStrc* it = Inv::GetFirstItem(m->pInventory); it && n < cap; it = Inv::GetNextItem(it))
            if (it->eAnimMode.eItemMode == 1) itemExtra(it, out, n);   // worn only
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_runeword_defs(BotRuneword* out, int cap) {
    int n = 0;
    for (int i = 0; i < 512 && n < cap; i++) {
        const D2RunesTxt* r = runeRow(i);
        if (!r) break;
        BotRuneword& b = out[n++];
        memset(&b, 0, sizeof b);
        b.index = i;
        snprintf(b.name, sizeof b.name, "%s", r->rune_name[0] ? r->rune_name : r->name);
        b.complete = r->complete; b.server = r->server;
        const int runes[6] = {r->rune1, r->rune2, r->rune3, r->rune4, r->rune5, r->rune6};
        for (int k = 0; k < 6; k++) {
            if (runes[k] <= 0) break;
            const D2ItemsTxt* t = D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)runes[k]);
            if (!t) break;
            codeToStr(t->dwCode, b.runes[b.nrunes++]);
        }
        const short it[6] = {r->itype1, r->itype2, r->itype3, r->itype4, r->itype5, r->itype6};
        const short et[3] = {r->etype1, r->etype2, r->etype3};
        for (short x : it) if (x > 0) b.itypes[b.nitypes++] = x;
        for (short x : et) if (x > 0) b.etypes[b.netypes++] = x;
    }
    return n;
}

extern "C" int bot_cube_recipes(BotCubeRecipe* out, int cap) {
    int n = 0;
    const int count = D2Common::Txt::Cube::GetRecipeCount();
    for (int i = 0; i < count && n < cap; i++) {
        const D2CubeMainTxt* r = D2Common::Txt::Cube::GetRecipeByIndex(i);
        if (!r || !r->nEnabled || r->nOp != 0 || r->nNumInputs < 1 || r->nClass != 0xFF) continue;
        BotCubeRecipe b;
        memset(&b, 0, sizeof b);
        bool good = true;
        int items = 0;  // nNumInputs counts items ("r01,qty=3" is 3), not input fields
        for (const D2CubeInputStrc& in : r->pInputItem) {
            if (!in.wFlagsAndUpgrade) continue;  // unused field
            if (b.nin == 3) { good = false; break; }
            const D2ItemsTxt* t = (in.wFlagsAndUpgrade & 0xFFFF) == 1 ? D2Common::DATATBLS::ItemTbls::ItemsGetLine(in.nItemClassId) : nullptr;  // useitem and nothing else (no quality, type or socket conditions)
            if (!t || in.nQuality) { good = false; break; }
            codeToStr(t->dwCode, b.in[b.nin]);
            b.inQty[b.nin] = in.nQuantity ? in.nQuantity : 1;
            items += b.inQty[b.nin++];
        }
        const D2CubeOutputStrc& o = r->pOutputItem[0];
        const D2ItemsTxt* ot = (o.wFlagsAndUpgrade & 0xFFFF) == 0 ? D2Common::DATATBLS::ItemTbls::ItemsGetLine(o.nItemClassId) : nullptr;  // plain output: no mods, quality or upgrade tier
        if (!good || items != r->nNumInputs || !ot || o.nQuality || r->pOutputItem[1].nItemClassId || r->pOutputItem[2].nItemClassId) continue;
        codeToStr(ot->dwCode, b.out);
        b.outQty = o.nQuantity ? o.nQuantity : 1;
        out[n++] = b;
    }
    return n;
}

// the gamble offers. The engine keeps them in a per-player inventory of the NPC (GetPlayerProxyInventory, the same chain the
// buy handler checks for tab 2), built when the gamble menu (0x38 action 2) is selected. price = gamble price (transaction type 2).
extern "C" int bot_gamble_items(const char* g, const char* c, uint32_t npcGuid, BotStoreItem* out, int cap) {
    int n = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
        D2UnitStrc* npc = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, npcGuid);
        if (!npc || !pd || pGame->nDifficulty > 2) return 0;
        n = 0;
        D2InventoryStrc* inv = D2Game::UNIT::sunitproxy::GetPlayerProxyInventory(pGame, p, npc);
        for (D2UnitStrc* it = inv ? D2Common::INVENTORY::Inventory::GetFirstItem(inv) : nullptr; it && n < cap; it = D2Common::INVENTORY::Inventory::GetNextItem(it)) {
            if (it->eUnitType != 4) continue;
            BotStoreItem& o = out[n++];
            memset(&o, 0, sizeof o);
            o.id = it->nUnitGUID;
            const uint32_t code = D2Common::ITEMS::Items::GetItemsTxtCode(it);
            memcpy(o.code, &code, 4);
            for (int k = 3; k >= 0 && o.code[k] == ' '; k--) o.code[k] = 0;
            classify(o.code, &o.kind, &o.tier);
            o.qty = 1;
            o.price = D2Common::ITEMS::Items::CalcTransactionCostThunk(p, it, pGame->nDifficulty, pd->pQuestRecord[pGame->nDifficulty], (int)npc->nClassId, 2);
        }
        return 1;
    });
    return n;
}

// ---- Extra fields of the core reads: hooks called by bot_api.cpp after it filled an entry ----

void bot_ext_stats(::SGAMEDATA* pGame, D2UnitStrc* p, BotStats* o) {
    o->repairCost = 0;
    D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
    if (!pd || pGame->nDifficulty > 2) return;
    for (D2UnitStrc* it = p->pInventory ? D2Common::INVENTORY::Inventory::GetFirstItem(p->pInventory) : nullptr; it; it = D2Common::INVENTORY::Inventory::GetNextItem(it)) {
        if (it->eAnimMode.eItemMode != 1) continue;  // equipped
        const int d = durPct(it);
        if (d >= 0 && d < 100) o->repairCost += D2Common::ITEMS::Items::CalcTransactionCostThunk(p, it, pGame->nDifficulty, pd->pQuestRecord[pGame->nDifficulty], 154, 3);   // type 3 = repair (Charsi)
    }
}

static const int kResStat[6] = {36, 37, 39, 41, 43, 45};   // damageresist, magicresist, fireresist, lightresist, coldresist, poisonresist

// The tests the engine makes on the target of a corpse skill (D2Game/Skills/SkillBar.cpp Find Item and Find Potion, SkillNec.cpp Raise
// Skeleton), and the mark it leaves once a body has been used.
static int corpseUses(D2UnitStrc* u) {
    namespace S = D2Common::Skills;
    namespace St = D2Common::DATATBLS::ItemStats;
    if (!S::IsSelectableCorpse(u) || St::StatsGetState(u, STATE_corpse_noselect) || St::StatsGetState(u, STATE_corpse_nodraw)) return 0;
    return BOT_CORPSE_SEARCHABLE | (S::D2CheckIfCorpseIsConsumable(u, 0) ? BOT_CORPSE_RAISABLE : 0) | (S::IsCorpseValidForRevive(u) ? BOT_CORPSE_REVIVABLE : 0);
}

void bot_ext_monster(D2UnitStrc* u, BotMonster* bm) {
    bm->typeFlags = 0; bm->umods = 0; bm->superUnique = 0;
    if (D2UnitDataMonsterStrc* md = u->pUnitData.pUnitDataMonster) {
        bm->typeFlags = md->eMonsterType;
        if (md->eMonsterType & MONTYPE_SUPERUNIQUE) bm->superUnique = md->nBossNo;
        for (int k = 0; k < 9; k++) if (md->MonUModList[k] > 0 && md->MonUModList[k] < 64) bm->umods |= 1ull << md->MonUModList[k];
    }
    for (int k = 0; k < 6; k++) bm->res[k] = stat(u, kResStat[k]);
    bm->corpse = corpseUses(u);
}

void bot_ext_monster_info(D2UnitStrc* u, BotMonsterInfo* o) {
    for (int k = 0; k < 6; k++) o->res[k] = stat(u, kResStat[k]);
}

static int sellPrice(::SGAMEDATA* pGame, D2UnitStrc* p, D2UnitStrc* it) {
    D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
    if (!pd || pGame->nDifficulty > 2) return 0;
    return D2Common::ITEMS::Items::CalcTransactionCostThunk(p, it, pGame->nDifficulty, pd->pQuestRecord[pGame->nDifficulty], 148, 1);   // type 1 = sell
}

void bot_ext_item(::SGAMEDATA* pGame, D2UnitStrc* p, D2UnitStrc* it, BotItem* b) {
    D2UnitStrc* merc = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, p, PETTYPE_hireable, 1);
    if (merc && (merc->eUnitFlags & UNITFLAG_ISDEAD)) merc = nullptr;   // a dead mercenary wears nothing new
    const uint32_t m = it->eAnimMode.eItemMode;
    if (m == 4) b->loc = BIL_CURSOR;
    if (const D2UnitDataItemStrc* idata = it->pUnitData.pUnitDataItem) {
        b->page = (int)idata->ePage;
        const int fl = (int)idata->dwItemFlags;
        b->unid = (fl & 16) ? 0 : 1;              // ITEMFLAG_IDENTIFIED 0x10
        b->socketed = (fl & 2048) ? 1 : 0;        // ITEMFLAG_SOCKETED 0x800
        b->ethereal = (fl & 4194304) ? 1 : 0;     // ITEMFLAG_ETHEREAL 0x400000
        b->starter = (fl & 131072) ? 1 : 0;       // ITEMFLAG_BEGINNER 0x20000
        if (m == 0 && b->page == 4) b->loc = BIL_STASH;
    }
    if (b->loc == BIL_INVENTORY || b->loc == BIL_EQUIPPED || b->loc == BIL_CURSOR || b->loc == BIL_STASH) equipInfo(p, it, b, merc);
    else itemSize(it, &b->w, &b->h);
    D2UnitDataPlayerStrc* pd = D2Common::Units::GetPlayerData(p);
    if ((b->loc == BIL_INVENTORY || b->loc == BIL_STASH) && b->kind == BIK_OTHER) b->sellValue = sellPrice(pGame, p, it);
    if ((b->loc == BIL_EQUIPPED || b->loc == BIL_INVENTORY || b->loc == BIL_STASH) && pd && pGame->nDifficulty <= 2 && b->durPct >= 0 && b->durPct < 100 && !b->ethereal)
        b->repairCost = D2Common::ITEMS::Items::CalcTransactionCostThunk(p, it, pGame->nDifficulty, pd->pQuestRecord[pGame->nDifficulty], 154, 3);   // type 3 = repair
}

void bot_ext_ground(::SGAMEDATA* pGame, D2UnitStrc* p, D2UnitStrc* u, BotGroundItem* o) {
    classify(o->code, &o->kind, &o->tier);
    o->amount = !strcmp(o->code, "gld") ? stat(u, 14) : 0;   // STAT_GOLD
    itemSize(u, &o->w, &o->h);
    if (o->kind == BIK_OTHER && strcmp(o->code, "gld")) {
        equipInfo(p, u, &o->gear);
        // equipInfo leaves the fields bot_items fills itself; a zero durability read as "broken" and no equipment was ever picked up.
        memcpy(o->gear.code, o->code, sizeof o->gear.code);
        o->gear.durPct = durPct(u);
        o->gear.qty = 1;
        o->gear.sellValue = sellPrice(pGame, p, u);
    }
}

// ---- States, missiles, pets, players, selected skills, objects ----
namespace {
D2UnitStrc* unit(::SGAMEDATA* pGame, int type, uint32_t guid) {
    if (type < 0 || type > 5 || guid == 0xFFFFFFFF) return nullptr;
    return D2Game::UNIT::SUnit::FindUnitFromTable(pGame, (eD2UnitType)type, guid);
}
// StatsGetState answers for players, monsters and missiles only (D2Common/DataTbls/ItemStats.cpp:29).
D2UnitStrc* stateUnit(::SGAMEDATA* pGame, int type, uint32_t guid) {
    return type == 0 || type == 1 || type == 3 ? unit(pGame, type, guid) : nullptr;
}
int levelOf(D2UnitStrc* u) {
    D2RoomStrc* r = D2Common::Units::UnitGetRoom(u);
    return r ? (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(r) : -1;
}
}  // namespace

extern "C" int bot_unit_states(const char* g, const char* c, int unitType, uint32_t guid, BotState* out, int cap) {
    int n = -1;
    if (!out || cap < 0) return -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        D2UnitStrc* u = stateUnit(pGame, unitType, guid);
        if (!u) return 0;
        n = 0;
        // States.txt has a few hundred rows at most; the engine answers 0 past the last one.
        for (int s = 1; s < 256 && n < cap; s++) {
            if (!D2Common::DATATBLS::ItemStats::StatsGetState(u, (eD2States)s)) continue;
            D2StatListExStrc* list = D2Common::Stats::StatsEx::GetStatsByState(u, (eD2States)s);
            const int end = list ? D2Common::Stats::StatsEx::GetExpireFrame(list) : 0;
            const int left = end - (int)pGame->dwGameFrame;
            out[n++] = BotState{s, end > 0 ? (left > 0 ? left : 0) : -1};
        }
        return 1;
    });
    return n;
}

extern "C" int bot_has_state(const char* g, const char* c, int unitType, uint32_t guid, int state) {
    int r = -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        D2UnitStrc* u = stateUnit(pGame, unitType, guid);
        if (!u || state < 0) return 0;
        r = D2Common::DATATBLS::ItemStats::StatsGetState(u, (eD2States)state) ? 1 : 0;
        return 1;
    });
    return r;
}

extern "C" int bot_missiles(const char* g, const char* c, int maxDist, BotMissile* out, int cap) {
    int n = 0;
    if (!out || cap < 0) return -1;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        namespace M = D2Common::Units::Missile;
        tagPOINT me = {};
        D2Common::Units::GetCoords(p, &me);
        D2RoomStrc* room = D2Common::Units::UnitGetRoom(p);
        if (!room) return 1;
        for (uint32_t i = 0; i < room->nRoomListCount && room->ppRoomList; i++) {
            D2RoomStrc* r = room->ppRoomList[i];
            for (D2UnitStrc* u = r ? r->pUnitList : nullptr; u && n < cap; u = u->pRoomNext) {
                if (u->eUnitType != 3) continue;
                tagPOINT pt = {};
                D2Common::Units::GetCoords(u, &pt);
                const long dx = pt.x - me.x, dy = pt.y - me.y;
                if (dx * dx + dy * dy > (long)maxDist * maxDist) continue;
                BotMissile& m = out[n++];
                memset(&m, 0, sizeof m);
                m.id = u->nUnitGUID;
                m.classId = (int)u->nClassId;
                m.x = pt.x; m.y = pt.y;
                m.ownerType = -1;
                // D2DynamicPathStrc::tTargetCoord (D2Common.h): two 16-bit cells at +0x10, before any pointer, so the same offset here.
                if (const uint16_t* path = (const uint16_t*)u->pPath.pDynamicPath) { m.targetX = path[8]; m.targetY = path[9]; }
                if (D2UnitStrc* owner = D2Game::UNIT::SUnit::GetOwnerUnit(pGame, u)) { m.ownerType = (int)owner->eUnitType; m.ownerId = owner->nUnitGUID; }
                if (u->pUnitData.pUnitDataMissile) {
                    m.skill = (int)M::GetSkillId(u);
                    m.level = M::GetLevel(u);
                }
            }
        }
        return 1;
    });
    return ok ? n : -1;
}

namespace {
struct PetWalk { BotPet* out; int cap, n; };
void __fastcall addPet(::SGAMEDATA*, D2UnitStrc* owner, D2UnitStrc* pet, void* ctx) {
    PetWalk& w = *(PetWalk*)ctx;
    if (!owner || !pet || w.n >= w.cap) return;
    tagPOINT pt = {};
    D2Common::Units::GetCoords(pet, &pt);
    w.out[w.n++] = BotPet{pet->nUnitGUID, owner->nUnitGUID, D2Game::PLAYER::PlayerPets::GetOwnersPetType(owner, (int32_t)pet->nUnitGUID),
                          (int)pet->nClassId, pt.x, pt.y, stat(pet, 6) >> 8, stat(pet, 7) >> 8};
}
}  // namespace

extern "C" int bot_pets(const char* g, const char* c, BotPet* out, int cap) {
    PetWalk w{out, cap, 0};
    if (!out || cap < 0) return -1;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        for (D2ClientStrc* cl = pGame->pClient; cl; cl = cl->pNext)
            if (cl->pPlayer && D2Common::Units::GetPlayerData(cl->pPlayer)) D2Game::PLAYER::PlayerPets::PetsForEach(pGame, cl->pPlayer, addPet, &w);
        return 1;
    });
    return ok ? w.n : -1;
}

extern "C" int bot_players(const char* g, const char* c, BotPlayer* out, int cap) {
    int n = 0;
    if (!out || cap < 0) return -1;
    const int ok = withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        for (D2ClientStrc* cl = pGame->pClient; cl && n < cap; cl = cl->pNext) {
            D2UnitStrc* u = cl->pPlayer;
            if (!u) continue;
            BotPlayer& b = out[n++];
            memset(&b, 0, sizeof b);
            b.id = u->nUnitGUID;
            snprintf(b.name, sizeof b.name, "%.*s", (int)sizeof b.name - 1, cl->szCharName);
            b.classId = (int)u->nClassId;
            b.level = stat(u, 12);
            tagPOINT pt = {};
            D2Common::Units::GetCoords(u, &pt);
            b.x = pt.x; b.y = pt.y;
            b.life = stat(u, 6) >> 8; b.maxlife = stat(u, 7) >> 8;
            b.levelId = levelOf(u);
            b.party = D2Game::UNIT::Party::GetPartyIdFromUnit(pGame, u);
        }
        return 1;
    });
    return ok ? n : -1;
}

extern "C" int bot_selected_skills(const char* g, const char* c, BotSelectedSkills* out) {
    if (!out) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA*, D2UnitStrc* p) {
        if (!p->pSkillsList) return 0;
        const D2SkillStrc* l = p->pSkillsList->pLeftSkill;
        const D2SkillStrc* r = p->pSkillsList->pRightSkill;
        out->left = l && l->pRecord ? l->pRecord->skill : -1;
        out->right = r && r->pRecord ? r->pRecord->skill : -1;
        out->leftItem = l ? (uint32_t)l->nOwnerGUID : BOT_SKILL_OWNER_SELF;
        out->rightItem = r ? (uint32_t)r->nOwnerGUID : BOT_SKILL_OWNER_SELF;
        return 1;
    });
}

namespace {
template <class F> int withClient(const char* g, const char* c, F fn) {
    return withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc* p) {
        for (D2ClientStrc* cl = pGame->pClient; cl; cl = cl->pNext)
            if (cl->pPlayer == p) { fn(cl); return 1; }
        return 0;
    });
}
}  // namespace

extern "C" int bot_hotkeys(const char* g, const char* c, BotHotkey* out, int cap) {
    int n = 0;
    if (!out || cap < 0) return -1;
    const int ok = withClient(g, c, [&](D2ClientStrc* cl) {
        for (int i = 0; i < 16 && n < cap; i++) {
            const D2ClientHotKeyStrc& k = cl->pHotKeys[i];
            if (k.wSkillId < 0) continue;
            out[n++] = BotHotkey{i, k.wSkillId, k.byHand ? 1 : 0, (uint32_t)k.nItemGUID};
        }
    });
    return ok ? n : -1;
}

extern "C" int bot_weapon_set(const char* g, const char* c) {
    int r = -1;
    withClient(g, c, [&](D2ClientStrc* cl) { r = cl->bWeaponSwap ? 1 : 0; });
    return r;
}

extern "C" int bot_item_charges(const char* g, const char* c, uint32_t itemId, BotCharge* out, int cap) {
    int n = -1;
    if (!out || cap < 0) return -1;
    withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        D2UnitStrc* it = unit(pGame, 4, itemId);
        if (!it || !it->pUnitData.pUnitDataItem) return 0;
        n = 0;
        const bool identified = (it->pUnitData.pUnitDataItem->dwItemFlags & 0x10) != 0;
        if (!identified && D2Common::ITEMS::Items::GetItemQuality(it) >= 4) return 1;
        D2StatStrc ch[16];                                         // item_charged_skill, as in equipInfo
        const int found = D2Common::Stats::StatsEx::GetItemStatBonusValues(it, 204, ch, 16);
        for (int i = 0; i < found && n < cap; i++) {
            const int layer = (uint16_t)ch[i].uKey.sKey.wSubIndex;
            out[n++] = BotCharge{layer >> 6, layer & 63, ch[i].nStatValue & 0xff, (ch[i].nStatValue >> 8) & 0xff};
        }
        return 1;
    });
    return n;
}

extern "C" int bot_object_info(const char* g, const char* c, uint32_t guid, BotObjectInfo* out) {
    if (!out) return 0;
    return withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        D2UnitStrc* u = unit(pGame, 2, guid);
        if (!u || !u->pUnitData.pUnitDataObject) return 0;
        memset(out, 0, sizeof *out);
        out->classId = (int)u->nClassId;
        out->mode = (int)u->eAnimMode.eMonsterMode;
        out->shrine = -1;
        if (const D2ShrinesTxt* s = D2Common::Units::GetShrineTxtRecordFromObject(u)) {
            out->shrine = s->nCode;
        }
        // Town portal (59) and permanent red portal (60): D2UnitDataObjectStrc::nShrineId, the byte after the Objects.txt line pointer,
        // holds the destination level (D2Game/Objects/ObjectsMode.cpp, OBJECTS_CreatePortalObject).
        if (u->nClassId == 59 || u->nClassId == 60) out->portalLevel = ((const uint8_t*)u->pUnitData.pUnitDataObject)[sizeof(void*)];
        return 1;
    });
}

extern "C" int bot_identify_item(const char* g, const char* c, uint32_t itemId) {
    return withPlayer(g, c, [&](::SGAMEDATA* pGame, D2UnitStrc*) {
        D2UnitStrc* it = unit(pGame, 4, itemId);
        if (!it || !it->pUnitData.pUnitDataItem) return 0;
        it->pUnitData.pUnitDataItem->dwItemFlags |= 0x10;
        return 1;
    });
}
