// Plays the first quest of the campaign bots in a toy world, without the engine and without game files.
//
// The world is a few rectangles of ground with a town, a field and a cave, monsters that bite, a vendor and an NPC. It answers
// the reads of bot_api.h and obeys the packets of bot_actions.cpp, as simply as it can. It proves that the campaign runtime
// (campaign.cpp, navigate.cpp, fight.cpp, town.cpp, quests.cpp) holds together: it travels, fights, levels up, shops, dies,
// starts again and finishes. It proves nothing about the real game, whose rules are far richer than this file.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "campaign/bot.h"
#include "campaign/builds.h"

namespace {
struct Area {
    int id, x, y, w, h;
};
const Area kAreas[] = {
    {kRogueEncampment, 0, 0, 80, 80}, {kBloodMoor, 80, 0, 160, 80}, {kColdPlains, 240, 0, 120, 80}, {kDenOfEvil, 500, 0, 100, 80}};
const Cell kCaveMouth{200, 60}, kCaveExit{505, 40};
enum { AkaraId = 1, CharsiId = 2, KashyaId = 3, StairsDown = 50, StairsUp = 51, PortalOut = 60, PortalBack = 61, FirstMonster = 1000 };

struct World {
    // What the save keeps.
    int xp = 0, statPoints = 0, skillPoints = 0, gold = 0, vit = 25;
    std::vector<std::pair<int, int>> skills;  // id, points
    std::vector<BotItem> items;
    bool denGoal = false, denDone = false;
    // The game.
    int frame = 0, life = 50, mana = 30, mode = 1, modeEnds = 0;
    double x = 40, y = 45;
    Cell target{40, 45};
    int left = 0, right = 0;
    uint32_t npc = 0;
    Cell portal{0, 0};
    std::vector<BotMonster> monsters;
    std::vector<BotGroundItem> ground;
    uint32_t nextId = 5000;
    int joins = 0, deaths = 0, bites = 1, bought = 0, returns = 0, sent[256] = {};
} W;

int charLevel() { return 1 + W.xp / 6; }
int maxLife() { return 50 + 10 * charLevel() + W.vit; }
const Area* areaOf(double x, double y) {
    for (const Area& a : kAreas)
        if (x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h) return &a;
    return nullptr;
}
int levelNow() { return areaOf(W.x, W.y)->id; }
bool freeCell(int x, int y) {
    const Area* a = areaOf(x, y);
    if (!a) return false;
    const bool gate = y >= 30 && y < 50 && x > 0 && x < 359;  // the way from field to field
    if (!gate && (x == a->x || x == a->x + a->w - 1)) return false;
    if (a->id == kDenOfEvil && (x == a->x || x == a->x + a->w - 1)) return false;
    if (y == a->y || y == a->y + a->h - 1) return false;
    if (a->id == kBloodMoor && x == 160 && y > 10) return false;  // a long wall to walk around
    if (a->id == kDenOfEvil && x == 550 && y < 65) return false;
    return true;
}
double away(int x, int y) { return distance({(int)W.x, (int)W.y}, {x, y}); }

BotItem makeItem(const char* code, int kind, int tier) {
    BotItem i = {};
    snprintf(i.code, sizeof i.code, "%s", code);
    snprintf(i.name, sizeof i.name, "%s", code);
    i.id = W.nextId++, i.kind = kind, i.tier = tier, i.qty = i.w = i.h = i.identified = i.reqOk = 1, i.durPct = -1;
    return i;
}
void addToBag(BotItem i) {
    int x, y;
    if (!backpackSpot(W.items, i.w, i.h, &x, &y)) return;
    i.loc = BIL_INVENTORY, i.x = x, i.y = y;
    W.items.push_back(i);
}

void hurt(uint32_t id, int damage) {
    for (BotMonster& m : W.monsters) {
        if (m.id != id || m.life <= 0) continue;
        m.life -= damage;
        if (m.life > 0) return;
        m.life = 0, m.mode = 12;
        const int before = charLevel();
        W.xp++;
        if (charLevel() > before) W.statPoints += 5, W.skillPoints++, W.life = maxLife();
        BotGroundItem g = {};
        g.id = W.nextId++, g.x = m.x, g.y = m.y, g.w = g.h = 1, g.qty = g.amount = 40;
        snprintf(g.code, sizeof g.code, "gld");
        W.ground.push_back(g);
        if (std::none_of(W.monsters.begin(), W.monsters.end(), [](const BotMonster& o) { return o.life > 0 && o.x >= 500; }))
            W.denGoal = true;
    }
}

uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
int u16(const uint8_t* p) { return p[0] | p[1] << 8; }
void swing(int skill, uint32_t id) {
    W.mode = 7, W.modeEnds = W.frame + 10;
    for (const BotMonster& m : W.monsters)
        if (m.id == id && away(m.x, m.y) <= (skill ? 20 : 4) && W.mana >= 1) return W.mana -= skill != 0, hurt(id, skill ? 12 : 6);
}

// The server side of the packets this quest needs.
void receive(const uint8_t* p, size_t) {
    W.sent[p[0]]++;
    if (W.life <= 0 && p[0] != 0x41 && p[0] != 0x69) return;
    switch (p[0]) {
        case 0x03: W.target = {u16(p + 1), u16(p + 3)}; break;
        case 0x06:
            if (u32(p + 1) == BOT_UNIT_MONSTER) swing(W.left, u32(p + 5));
            break;
        case 0x0D: swing(W.right, u32(p + 5)); break;
        case 0x05:
        case 0x0C: W.mode = 10, W.modeEnds = W.frame + 10; break;
        case 0x3C: (p[4] & 0x80 ? W.left : W.right) = (int)(u32(p + 1) & 0x7FFFFFFF); break;
        case 0x3A:
            if (W.statPoints > 0) W.statPoints--, W.vit += p[1] == VIT;
            break;
        case 0x3B: {
            if (W.skillPoints < 1) break;
            W.skillPoints--;
            const auto s = std::find_if(W.skills.begin(), W.skills.end(), [&](const auto& k) { return k.first == u16(p + 1); });
            if (s != W.skills.end())
                s->second++;
            else
                W.skills.push_back({u16(p + 1), 1});
            break;
        }
        case 0x13: {
            const uint32_t type = u32(p + 1), id = u32(p + 5);
            if (type == BOT_UNIT_WARP && id == StairsDown && away(kCaveMouth.x, kCaveMouth.y) < 10)
                W.x = kCaveExit.x + 3, W.y = kCaveExit.y;
            else if (type == BOT_UNIT_WARP && id == StairsUp && away(kCaveExit.x, kCaveExit.y) < 10)
                W.x = kCaveMouth.x, W.y = kCaveMouth.y - 3;
            else if (type == BOT_UNIT_OBJECT && id == PortalOut && W.portal.x)
                W.x = 45, W.y = 60;
            else if (type == BOT_UNIT_OBJECT && id == PortalBack && W.portal.x)
                W.x = W.portal.x, W.y = W.portal.y, W.portal = {}, W.returns++;
            else if (type == BOT_UNIT_MONSTER && id <= KashyaId) {
                W.npc = id;
                if (id == AkaraId) W.life = maxLife();
                break;
            } else
                break;
            W.target = {(int)W.x, (int)W.y};
            break;
        }
        case 0x30: W.npc = 0; break;
        case 0x31:
            if (W.npc == AkaraId && u32(p + 1) == AkaraId && u16(p + 5) == 76 && W.denGoal && !W.denDone) W.denDone = true, W.skillPoints++;
            break;
        case 0x32:
            if (W.npc == AkaraId && W.gold >= 30)
                W.gold -= 30, W.bought++, addToBag(u32(p + 5) == 900 ? makeItem("hp1", BIK_HEALTH, 1) : makeItem("tsc", BIK_TP_SCROLL, 0));
            break;
        case 0x63:
            if (std::count_if(W.items.begin(), W.items.end(), [](const BotItem& i) { return i.loc == BIL_BELT; }) < 4)
                for (BotItem& i : W.items)
                    if (i.id == u32(p + 1)) i.loc = BIL_BELT;
            break;
        case 0x26:
        case 0x20:
            for (size_t i = 0; i < W.items.size(); i++) {
                if (W.items[i].id != u32(p + 1)) continue;
                if (p[0] == 0x26)
                    W.life = std::min(maxLife(), W.life + 45);
                else
                    W.portal = {(int)W.x, (int)W.y};
                W.items.erase(W.items.begin() + (long)i);
                break;
            }
            break;
        case 0x16:
            for (size_t i = 0; i < W.ground.size(); i++)
                if (W.ground[i].id == u32(p + 5) && away(W.ground[i].x, W.ground[i].y) < 8) {
                    W.gold += W.ground[i].amount;
                    W.ground.erase(W.ground.begin() + (long)i);
                    break;
                }
            break;
        case 0x41: W.life = maxLife(), W.mode = 1, W.x = 40, W.y = 45, W.target = {40, 45}, W.gold /= 2; break;
        default: break;
    }
}

void step() {
    W.frame++;
    if (W.life <= 0) return;
    if (W.mode != 1 && W.frame >= W.modeEnds) W.mode = 1;
    if (W.mode == 1) {
        const double dx = W.target.x - W.x, dy = W.target.y - W.y, d = std::max(std::abs(dx), std::abs(dy));
        if (d > 0) {
            const double part = std::min(1.0, 0.4 / d), nx = W.x + dx * part, ny = W.y + dy * part;
            if (freeCell((int)nx, (int)ny))
                W.x = nx, W.y = ny;
            else
                W.target = {(int)W.x, (int)W.y};
        }
    }
    if (W.frame % 25 == 0 && W.mana < 30) W.mana++;
    for (BotMonster& m : W.monsters) {
        const double d = away(m.x, m.y);
        if (m.life <= 0 || d > 15 || levelNow() != areaOf(m.x, m.y)->id) continue;
        if (d > 2 && W.frame % 6 == 0) {
            const int nx = m.x + (W.x > m.x + 1 ? 1 : W.x < m.x - 1 ? -1 : 0), ny = m.y + (W.y > m.y + 1 ? 1 : W.y < m.y - 1 ? -1 : 0);
            if (freeCell(nx, ny)) m.x = nx, m.y = ny;
        }
        if (d <= 3 && W.frame % 20 == 0) W.life -= W.joins == 1 ? W.bites : 1 + W.bites / 6;  // the first game is the hard one
    }
    if (W.life <= 0) W.life = 0, W.mode = 17, W.deaths++;
}

}  // namespace

// ---- The host -------------------------------------------------------------------------------------------------------------
const char* hostGameName() { return "toy"; }
const char* hostCharName() { return "Toy"; }
int runHost(const HostConfig&, const std::function<int()>& bot) { return bot(); }
void hostTick() { step(); }
bool hostJoin(uint32_t seed) {
    srand(seed);
    W.joins++;
    W.life = maxLife(), W.mana = 30, W.mode = 1, W.x = 40, W.y = 45, W.target = {40, 45}, W.npc = 0, W.portal = {};
    W.monsters.clear(), W.ground.clear();
    for (int i = 0; i < 45; i++) {
        const bool den = i >= 30;
        BotMonster m = {};
        do m.x = den ? 520 + rand() % 75 : 100 + rand() % 230, m.y = 4 + rand() % 72;
        while (!freeCell(m.x, m.y));
        m.id = (uint32_t)(FirstMonster + W.joins * 100 + i), m.type = 19, m.life = m.maxlife = den ? 30 : 15, m.mode = 1;
        W.monsters.push_back(m);
    }
    return true;
}
bool hostLeave() { return W.life > 0; }

// ---- The reads ---------------------------------------------------------------------------------------------------------------
extern "C" {
BotStatus bot_last_error(void) { return BOT_OK; }
int bot_game_frame(const char*) { return W.frame; }
int bot_level_id(const char*, const char*) { return levelNow(); }
int bot_self_resists(const char*, const char*, int out[4]) { return out[0] = out[1] = out[2] = out[3] = 0, 1; }
int bot_self_mode(const char*, const char*) { return W.mode; }
int bot_self(const char*, const char*, BotSelf* o) {
    *o = {9, (int)W.x, (int)W.y, W.life, maxLife(), (uint32_t)W.xp, charLevel()};
    return 1;
}
int bot_stats(const char*, const char*, BotStats* o) {
    *o = {};
    o->mana = W.mana, o->maxmana = 30, o->gold = W.gold, o->statPoints = W.statPoints, o->skillPoints = W.skillPoints;
    o->str = o->dex = o->ene = 99, o->vit = W.vit, o->minDurPct = 100;
    o->strTotal = o->str, o->dexTotal = o->dex, o->vitTotal = o->vit, o->eneTotal = o->ene;
    return 1;
}
int bot_monsters(const char*, const char*, int range, BotMonster* out, int cap) {
    int n = 0;
    if (levelNow() == kRogueEncampment) {
        const struct {
            uint32_t id;
            int type, x, y;
        } folk[] = {{AkaraId, kAkara, 60, 20}, {CharsiId, kCharsi, 15, 20}, {KashyaId, kKashya, 20, 65}};
        for (const auto& f : folk) {
            if (away(f.x, f.y) > range || n >= cap) continue;
            out[n] = {};
            out[n].id = f.id, out[n].type = f.type, out[n].x = f.x, out[n].y = f.y, out[n].life = out[n].maxlife = 1, out[n].mode = 1;
            n++;
        }
    }
    for (const BotMonster& m : W.monsters)
        if (n < cap && away(m.x, m.y) <= std::min(range, 50)) out[n++] = m;
    return n;
}
int bot_monster_info(const char*, const char*, uint32_t id, BotMonsterInfo* o) {
    *o = {};
    o->npc = id < FirstMonster, o->alignment = o->npc;
    return 1;
}
int bot_items(const char*, const char*, BotItem* out, int cap) {
    const int n = std::min(cap, (int)W.items.size());
    std::copy_n(W.items.begin(), n, out);
    return n;
}
int bot_skills(const char*, const char*, BotSkill* out, int) {
    int n = 0;
    for (const auto& s : W.skills) out[n++] = {s.first, s.second, 0, 0};
    return n;
}
int bot_skill_desc(int, BotSkillDesc* o) { return o->page = o->row = o->col = 1; }
int bot_ground_items(const char*, const char*, int range, BotGroundItem* out, int cap) {
    int n = 0;
    for (const BotGroundItem& g : W.ground)
        if (n < cap && away(g.x, g.y) <= range) out[n++] = g;
    return n;
}
int bot_objects(const char*, const char*, int range, BotObject* out, int) {
    if (!W.portal.x) return 0;
    const bool town = levelNow() == kRogueEncampment;
    const BotObject o =
        town ? BotObject{PortalBack, kObjTownPortal, 45, 60, 2} : BotObject{PortalOut, kObjTownPortal, W.portal.x, W.portal.y, 2};
    if (away(o.x, o.y) > range) return 0;
    out[0] = o;
    return 1;
}
int bot_warp_units(const char*, const char*, int range, BotObject* out, int) {
    const int level = levelNow();
    if (level != kBloodMoor && level != kDenOfEvil) return 0;
    const Cell c = level == kBloodMoor ? kCaveMouth : kCaveExit;
    if (away(c.x, c.y) > std::min(range, 50)) return 0;
    out[0] = {(uint32_t)(level == kBloodMoor ? StairsDown : StairsUp), 0, c.x, c.y, 0};
    return 1;
}
int bot_level_rect(const char*, const char*, int id, int* x, int* y, int* w, int* h) {
    for (const Area& a : kAreas)
        if (a.id == id) return *x = a.x, *y = a.y, *w = a.w, *h = a.h, 1;
    return 0;
}
int bot_level_point(const char*, const char*, int, int, int*, int*) { return 0; }
int bot_level_map(const char*, const char*, int id, int x0, int y0, int w, int h, uint8_t* out) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const Area* a = areaOf(x0 + x, y0 + y);
            out[y * w + x] = !a || a->id != id ? 0 : freeCell(x0 + x, y0 + y) ? 2 : 1;
        }
    return 1;
}
int bot_collision(const char*, const char*, int x0, int y0, int w, int h, uint8_t* out) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {  // the rooms around the player only, as the engine loads them
            const Area* a = areaOf(x0 + x, y0 + y);
            out[y * w + x] = !a || away(x0 + x, y0 + y) > 40 ? 0 : freeCell(x0 + x, y0 + y) ? 2 : 1;
        }
    return 1;
}
int bot_level_exits(const char*, const char*, int id, BotLevelExit* out, int cap) {
    if (id != kBloodMoor && id != kDenOfEvil) return 0;
    const Cell c = id == kBloodMoor ? kCaveMouth : kCaveExit;
    if (cap < 1) return 0;
    out[0] = {};
    out[0].toLevel = id == kBloodMoor ? kDenOfEvil : kBloodMoor, out[0].hasWarp = 1, out[0].x = c.x, out[0].y = c.y;
    return 1;
}
int bot_level_info(int, BotLevelInfo* o) { return *o = {}, o->waypoint = -1, 1; }
int bot_level_name(int id, char* out, int cap) { return snprintf(out, (size_t)cap, "toy level %d", id) > 0; }
int bot_level_presets(const char*, const char*, int, BotPreset*, int) { return 0; }
int bot_level_waypoint(const char*, const char*, int, int*, int*) { return 0; }
int bot_waypoint_active(const char*, const char*, int) { return 0; }
int bot_object_is_door(int) { return 0; }
int bot_object_is_waypoint(int) { return 0; }
int bot_quest_state(const char*, const char*, int quest, int state) {
    if (quest != kQuestDen) return 0;
    return state == kStateCompleted ? W.denDone : state == kStateRewardAwaits ? W.denGoal && !W.denDone : 0;
}
int bot_staff_tomb(const char*, const char*) { return 0; }
int bot_merc(const char*, const char*, BotMerc* o) { return *o = {}, 0; }
int bot_merc_offers(const char*, const char*, uint32_t, BotMercOffer*, int) { return 0; }
int bot_player_corpse(const char*, const char*, BotCorpse*) { return 0; }
long long bot_interacted_npc(const char*, const char*) { return W.npc; }
int bot_store_items(const char*, const char*, uint32_t npc, BotStoreItem* out, int) {
    if (npc != AkaraId || W.npc != AkaraId) return 0;
    out[0] = {900, "hp1", BIK_HEALTH, 1, 30, 1, {}};
    out[1] = {901, "tsc", BIK_TP_SCROLL, 0, 30, 1, {}};
    return 2;
}
}

static int play(const char* title, ClassBuild build, const char* wholeMap, int bites, int gold = 0) {
    W = World();
    W.gold = gold;
    W.bites = bites;
    W.items.push_back(makeItem("hp1", BIK_HEALTH, 1));
    W.items.back().loc = BIL_BELT;
    addToBag(makeItem("tsc", BIK_TP_SCROLL, 0));
    setenv("BOT_MAP", wholeMap, 1);
    setenv("BOT_UNTIL", "den", 1);
    printf("==== %s\n", title);
    Bot bot(build);
    const int code = bot.play();
    printf("==== %s: exit %d after %d frames, %d games, %d deaths, level %d, %d purchases\n", title, code, W.frame, W.joins, W.deaths,
           charLevel(), W.bought);
    const bool ok = code == 0 && W.denDone && charLevel() >= 3 && !W.skills.empty();
    if (!ok) fprintf(stderr, "campaign_sim: %s FAILED\n", title);
    return ok ? 0 : 1;
}

int main() {
    bot_set_sender(receive);
    int failures = play("caster, whole map", necromancerBuild(), "1", 1);
    failures += play("fighter, map found on foot", barbarianBuild(), "0", 1);
    failures += play("strong monsters", paladinBuild(), "1", 110);
    if (!W.deaths) fprintf(stderr, "campaign_sim: nobody died, so the return after a death was not played\n"), failures++;
    failures += play("trips to the vendor", assassinBuild(), "1", 30, 60);
    if (!W.bought || !W.returns) fprintf(stderr, "campaign_sim: %d purchases, %d returns by portal\n", W.bought, W.returns), failures++;
    return failures ? 1 : 0;
}
