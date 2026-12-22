#include "plan.h"

#include <map>
#include <queue>

#include "ids.h"

namespace {
struct Link {
    int a, b;
};
// Levels joined by a border, a passage or stairs.
const Link kLinks[] = {
    // Act 1
    {kRogueEncampment, kBloodMoor},
    {kBloodMoor, kColdPlains},
    {kBloodMoor, kDenOfEvil},
    {kColdPlains, kStonyField},
    {kColdPlains, kBurialGrounds},
    {kColdPlains, kCave1},
    {kCave1, kCave2},
    {kStonyField, kUndergroundPassage1},
    {kUndergroundPassage1, kUndergroundPassage2},
    {kUndergroundPassage1, kDarkWood},
    {kDarkWood, kBlackMarsh},
    {kBlackMarsh, kTamoeHighland},
    {kBlackMarsh, kForgottenTower},
    {kForgottenTower, kTowerCellar1},
    {kTowerCellar1, kTowerCellar2},
    {kTowerCellar2, kTowerCellar3},
    {kTowerCellar3, kTowerCellar4},
    {kTowerCellar4, kTowerCellar5},
    {kBlackMarsh, kHole1},
    {kHole1, kHole2},
    {kTamoeHighland, kPit1},
    {kPit1, kPit2},
    {kBurialGrounds, kCrypt},
    {kBurialGrounds, kMausoleum},
    {kTamoeHighland, kMonasteryGate},
    {kMonasteryGate, kOuterCloister},
    {kOuterCloister, kBarracks},
    {kBarracks, kJail1},
    {kJail1, kJail2},
    {kJail2, kJail3},
    {kJail3, kInnerCloister},
    {kInnerCloister, kCathedral},
    {kCathedral, kCatacombs1},
    {kCatacombs1, kCatacombs2},
    {kCatacombs2, kCatacombs3},
    {kCatacombs3, kCatacombs4},
    // Act 2
    {kLutGholein, kRockyWaste},
    {kRockyWaste, kDryHills},
    {kDryHills, kFarOasis},
    {kFarOasis, kLostCity},
    {kLostCity, kValleyOfSnakes},
    {kLutGholein, kSewers1},
    {kSewers1, kSewers2},
    {kSewers2, kSewers3},
    {kLutGholein, kHarem1},
    {kHarem1, kHarem2},
    {kHarem2, kPalaceCellar1},
    {kPalaceCellar1, kPalaceCellar2},
    {kPalaceCellar2, kPalaceCellar3},
    {kRockyWaste, kStonyTomb1},
    {kStonyTomb1, kStonyTomb2},
    {kDryHills, kHallsOfTheDead1},
    {kHallsOfTheDead1, kHallsOfTheDead2},
    {kHallsOfTheDead2, kHallsOfTheDead3},
    {kFarOasis, kMaggotLair1},
    {kMaggotLair1, kMaggotLair2},
    {kMaggotLair2, kMaggotLair3},
    {kLostCity, kAncientTunnels},
    {kValleyOfSnakes, kClawViper1},
    {kClawViper1, kClawViper2},
    {kCanyonOfTheMagi, 66},
    {kCanyonOfTheMagi, 67},
    {kCanyonOfTheMagi, 68},
    {kCanyonOfTheMagi, 69},
    {kCanyonOfTheMagi, 70},
    {kCanyonOfTheMagi, 71},
    {kCanyonOfTheMagi, 72},
    // Act 3. The Spider Forest meets the Flayer Jungle in some games only (route's `closed`).
    {kKurastDocks, kSpiderForest},
    {kSpiderForest, kGreatMarsh},
    {kGreatMarsh, kFlayerJungle},
    {kSpiderForest, kFlayerJungle},
    {kFlayerJungle, kLowerKurast},
    {kLowerKurast, kKurastBazaar},
    {kKurastBazaar, kUpperKurast},
    {kUpperKurast, kKurastCauseway},
    {kKurastCauseway, kTravincal},
    {kSpiderForest, kArachnidLair},
    {kSpiderForest, kSpiderCavern},
    {kFlayerJungle, kSwampyPit1},
    {kSwampyPit1, kSwampyPit2},
    {kSwampyPit2, kSwampyPit3},
    {kFlayerJungle, kFlayerDungeon1},
    {kFlayerDungeon1, kFlayerDungeon2},
    {kFlayerDungeon2, kFlayerDungeon3},
    {kKurastBazaar, kKurastSewers1},
    {kUpperKurast, kKurastSewers1},
    {kKurastSewers1, kKurastSewers2},
    {kKurastBazaar, kRuinedTemple},
    {kTravincal, kDurance1},
    {kDurance1, kDurance2},
    {kDurance2, kDurance3},
    // Act 4
    {kPandemoniumFortress, kOuterSteppes},
    {kOuterSteppes, kPlainsOfDespair},
    {kPlainsOfDespair, kCityOfTheDamned},
    {kCityOfTheDamned, kRiverOfFlame},
    {kRiverOfFlame, kChaosSanctuary},
    // Act 5
    {kHarrogath, kBloodyFoothills},
    {kBloodyFoothills, kFrigidHighlands},
    {kFrigidHighlands, kArreatPlateau},
    {kArreatPlateau, kCrystallinePassage},
    {kCrystallinePassage, kFrozenRiver},
    {kCrystallinePassage, kGlacialTrail},
    {kGlacialTrail, kDrifterCavern},
    {kGlacialTrail, kFrozenTundra},
    {kFrozenTundra, kAncientsWay},
    {kAncientsWay, kIcyCellar},
    {kAncientsWay, kArreatSummit},
    {kArreatSummit, kWorldstoneKeep1},
    {kWorldstoneKeep1, kWorldstoneKeep2},
    {kWorldstoneKeep2, kWorldstoneKeep3},
    {kWorldstoneKeep3, kThroneOfDestruction},
    {kNihlathaksTemple, kHallsOfAnguish},
    {kHallsOfAnguish, kHallsOfPain},
    {kHallsOfPain, kHallsOfVaught},
};
// One-way portals that stand in a level once their quest opened them.
const struct {
    int from, to, object;
} kPortals[] = {
    {kStonyField, kTristram, kObjPermanentPortal},
    {kPalaceCellar3, kArcaneSanctuary, kObjArcanePortal},
    {kArcaneSanctuary, kCanyonOfTheMagi, kObjPermanentPortal},
    {kHarrogath, kNihlathaksTemple, kObjPermanentPortal},
};
const int kLevels = 132;  // the levels of the campaign
int actOf(int level) { return level < 40 ? 1 : level < 75 ? 2 : level < 103 ? 3 : level < 109 ? 4 : 5; }
}  // namespace

int townOf(int act) {
    static const int towns[] = {kRogueEncampment, kLutGholein, kKurastDocks, kPandemoniumFortress, kHarrogath};
    return act >= 1 && act <= 5 ? towns[act - 1] : 0;
}

std::vector<Hop> route(int from, int to, const std::function<bool(int)>& hasWaypoint, const std::function<bool(int, int)>& closed) {
    struct Prev {
        int cost, from;
        Hop hop;
    };
    std::map<int, Prev> best;
    typedef std::pair<int, int> Entry;  // cost, level
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    best[from] = {0, 0, {}};
    open.push({0, from});
    while (!open.empty()) {
        const int cost = open.top().first, at = open.top().second;
        open.pop();
        if (cost > best[at].cost) continue;
        if (at == to) break;
        const auto relax = [&](Hop h, int price) {
            const auto it = best.find(h.to);
            if (it != best.end() && it->second.cost <= cost + price) return;
            best[h.to] = {cost + price, at, h};
            open.push({cost + price, h.to});
        };
        for (const Link& l : kLinks) {
            const int next = l.a == at ? l.b : l.b == at ? l.a : 0;
            if (next && !(closed && closed(at, next))) relax({HOP_WALK, next, 0}, 3);
        }
        for (const auto& p : kPortals)
            if (p.from == at) relax({HOP_PORTAL, p.to, p.object}, 3);
        if (hasWaypoint(at))
            for (int w = 1; w <= kLevels; w++)
                if (w != at && actOf(w) == actOf(at) && hasWaypoint(w)) relax({HOP_WAYPOINT, w, 0}, 2);
    }
    std::vector<Hop> hops;
    if (from == to || !best.count(to)) return hops;
    for (int l = to; l != from; l = best[l].from) hops.insert(hops.begin(), best[l].hop);
    return hops;
}

const std::vector<Quest>& questPlan() {
    // The levels are guesses for a lone character with the gear it finds; raise them if the bosses win.
    static const std::vector<Quest> plan = {
        {"den", 1, kQuestDen, 3, false, true},
        {"raven", 1, kQuestBloodRaven, 6, false, true},
        {"cain", 1, kQuestCain, 9, false, true},
        {"countess", 1, kQuestCountess, 12, false, false},
        {"malus", 1, kQuestMalus, 14, false, false},
        {"andariel", 1, kQuestAndariel, 17, true, false},
        {"radament", 2, kQuestRadament, 18, false, true},
        {"staff", 2, kQuestStaff, 19, true, false},
        {"summoner", 2, kQuestSummoner, 21, true, false},
        {"duriel", 2, kQuestDuriel, 24, true, true},
        {"lamesen", 3, kQuestLamEsen, 24, false, true},
        {"gidbinn", 3, kQuestGidbinn, 24, false, true},
        {"khalim", 3, kQuestKhalim, 25, true, false},
        {"mephisto", 3, kQuestMephisto, 26, true, false},
        {"izual", 4, kQuestIzual, 27, false, true},
        {"hellforge", 4, kQuestHellforge, 27, false, true},
        {"diablo", 4, kQuestDiablo, 29, true, false},
        {"shenk", 5, kQuestShenk, 29, false, false},
        {"barbarians", 5, kQuestBarbarians, 29, false, true},
        {"anya", 5, kQuestAnya, 30, false, true},
        {"nihlathak", 5, kQuestNihlathak, 31, false, false},
        {"ancients", 5, kQuestAncients, 32, true, false},
        {"baal", 5, kQuestBaal, 34, true, false},
    };
    return plan;
}

const Quest* nextQuest(int currentAct, const std::function<bool(const Quest&)>& done, const std::function<bool(const Quest&)>& skip) {
    for (const Quest& q : questPlan())
        if (q.act >= currentAct && !done(q) && !skip(q)) return &q;
    return nullptr;
}

int huntingGround(int act, int charLevel) {
    static const struct {
        int act, from, level;
    } grounds[] = {
        {1, 1, kBloodMoor},        {1, 3, kColdPlains},      {1, 6, kStonyField},       {1, 9, kDarkWood},
        {1, 11, kBlackMarsh},      {1, 13, kJail1},          {1, 15, kCatacombs2},      {2, 1, kRockyWaste},
        {2, 18, kDryHills},        {2, 20, kFarOasis},       {2, 22, kLostCity},        {3, 1, kSpiderForest},
        {3, 24, kFlayerJungle},    {3, 25, kKurastBazaar},   {4, 1, kOuterSteppes},     {4, 28, kCityOfTheDamned},
        {4, 29, kRiverOfFlame},    {5, 1, kBloodyFoothills}, {5, 29, kFrigidHighlands}, {5, 31, kCrystallinePassage},
        {5, 33, kWorldstoneKeep2},
    };
    int best = 0;
    for (const auto& g : grounds)
        if (g.act == act && charLevel >= g.from) best = g.level;
    return best;
}
