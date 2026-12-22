// The campaign bot: one object that plays a character from a save up to the end of Normal difficulty.
//
// The verbs below block: goTo(level) returns when the character stands in the level. That works because the bot runs on its
// own stack (host.cpp): every wait inside a verb is a call to tick(), which hands control back to the server until its next
// game frame. The code reads top to bottom, as a player would tell it, with no state machine.
//
// When a verb cannot do its job it throws Failed, and the quest loop (campaign.cpp) leaves the game and tries again in a new
// one: the quest record, the items and the experience are in the save, so nothing done before is lost.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "bot_api.h"
#include "build.h"
#include "grid.h"
#include "ids.h"
#include "plan.h"

struct Failed {
    std::string why;
};  // the current game cannot go on: leave it and try again
struct Died {
    int level;
};  // the character lies dead

const char kNoPortals[] = "out of town portals";
const int kSecond = 25;  // game frames: every duration below is in game time, whatever the speed

// host.cpp: the in-process server, the connection and the bot's own stack.
struct HostConfig {
    std::string dataDir, savePath, progressPath;
    int port = 4123, fps = 0, pumpMs = 0;
};
int runHost(const HostConfig& cfg, const std::function<int()>& bot);  // runs the server until bot() returns; its value
const char* hostGameName();
const char* hostCharName();
int hostCharClass();
void hostTick();               // gives the server one game frame
bool hostJoin(uint32_t seed);  // creates a game and enters it with the last save
bool hostLeave();              // leaves the game; true when the engine handed the save over, which goes to progressPath

class Bot {
public:
    explicit Bot(const ClassBuild& build) : build_(build) {}
    int play();  // the whole campaign (campaign.cpp); the process exit code

    // ---- The world around, read again on every tick ----
    const char* game = "";
    const char* name = "";
    BotSelf me = {};
    BotStats stats = {};
    int level = 0;                     // level id the character stands in
    int frame = 0;                     // game frames played by this process
    std::vector<BotMonster> hostiles;  // living monsters that can be fought, nearest first
    Cell pos() const { return {me.x, me.y}; }
    int act() const { return bot_level_act(level); }
    bool inTown() const { return bot_level_is_town(level) != 0; }

    // ---- Time (campaign.cpp) ----
    std::string around() const;  // the monsters nearby, for the log
    std::string lastSeconds() const;
    std::deque<std::string> trail_;  // one line per half second of a fight: what came before a death
    void tick();  // one game frame: refreshes the world, drinks potions; throws Died and Failed
    void wait(int frames);
    // Repeats `action` every `every` frames until `done` holds, at most `timeout` frames. Whether it held.
    bool until(const std::function<bool()>& done, int timeout, const std::function<void()>& action = nullptr, int every = kSecond);

    // ---- Movement (navigate.cpp) ----
    enum WalkFlags { FIGHT = 1, QUIET = 0 };
    bool walkTo(Cell goal, int within, int flags = FIGHT);  // inside the level; false when there is no way
    void goTo(int targetLevel);                             // any level of the act, by waypoints, stairs, borders and quest portals
    void goHome();                                          // to the town of the act, by portal when there is a scroll
    void takeWaypointOf(int targetLevel);                   // goes there and activates its waypoint (at once when it is active)
    void takePortal(int objectClass, int targetLevel);
    // Walks through the unseen parts of the level until `found` holds. False when everything was seen.
    bool explore(const std::function<bool()>& found, int flags = FIGHT);

    bool search(const std::function<bool()>& found);  // the same, and all of the level again when that found nothing

    // ---- Finding and using things (quests.cpp) ----
    bool findObject(int classId, BotObject* out);
    bool findMonster(int classId, BotMonster* out);  // NPCs too; dead ones too (life 0)
    // Walks to an object or a monster of the class: where it stands in view, else where the map puts it, else exploring.
    BotObject reachObject(int classId, int within = 4);
    BotMonster reachMonster(int classId, int within = 4);
    // Operates an object until `done` holds, or, without one, until it changes its mode.
    void useObject(int classId, const std::function<bool()>& done = nullptr, int tries = 10);
    void pickUp(const char* itemCode);  // a quest item lying in the level; at once when it is held
    bool has(const char* itemCode, BotItem* out = nullptr);
    void useItem(const char* itemCode);  // reads a quest book or scroll
    void talk(int npc, int message);     // tells the server the dialogue line `message` of the NPC was shown
    // Talks until `done` holds, some times over: NPCs walk away, and a line said too early is ignored by the server.
    void talk(int npc, int message, const std::function<bool()>& done);
    void transmute(const std::vector<const char*>& in, const char* out);  // Horadric Cube recipe
    void holdWeapon(const char* itemCode);                                // a quest weapon into the weapon hand
    bool questState(int quest, int state) { return bot_quest_state(game, name, quest, state) == 1; }
    bool questGoal(int quest);  // its goal is reached, the reward taken or not
    void travelToAct(int act);
    void runQuest(const Quest& q);
    // One quest that the plan names, per act; false for a key that is not of that act.
    bool actOne(const std::string& quest);
    bool actTwo(const std::string& quest);
    bool actThree(const std::string& quest);
    bool actFour(const std::string& quest);
    bool actFive(const std::string& quest);

    // ---- Fighting (fight.cpp) ----
    void clear(int radius);                              // fights until nothing hostile is within the radius
    void kill(int classId, bool uniqueOnly = false);     // finds one and kills it
    void clearLevel(const std::function<bool()>& done);  // explores and kills everything until `done` holds
    bool hostileWithin(int radius) const { return !hostiles.empty() && distance(pos(), {hostiles[0].x, hostiles[0].y}) <= radius; }
    void useLeft(int skill);  // selects a skill for the left button (only when it changes)
    void useRight(int skill);

    // ---- Town and gear (town.cpp) ----
    void townChores();               // heal, sell, repair, potions, scrolls, mercenary, gear
    void townTrip(const char* why);  // portal to town, chores, back through the portal
    bool needsTown();                // out of potions, broken gear or full bags
    void loot(int radius);           // picks up what is worth it
    void spendPoints();
    void recoverCorpse();
    std::vector<BotItem> items();

    void say(const char* topic, const char* format, ...) __attribute__((format(printf, 3, 4)));

private:
    struct LevelMap {
        Grid grid;
        SeenMap seen;
        std::vector<BotPreset> presets;
        bool whole = false;
    };

    // quests.cpp
    void lightCairnStones();
    void openDurielsLair();
    void forge();
    void breakPrisons();
    void surviveThrone();
    void fetch(int levelId, int objectClass, const char* itemCode);  // a quest item out of a chest or off an altar
    void needGoal(int quest);                                        // waits for the quest record; Failed when it does not change

    // campaign.cpp
    enum GameEnd { WON, PROGRESS, FAILED, NO_GAME };
    GameEnd playOneGame();  // one game, one quest
    void leaveGame(bool dead);
    bool questDone(const Quest& q);
    void drink();
    void beginGame();
    void look();  // refreshes the world
    void hunt(int wantedLevel);
    bool outOfMana();
    void restForMana(int from = 0);  // from: below this percentage, 0 for the usual one
    bool hunting_ = false;  // for gold or levels, not for a quest
    void earnGold();
    bool earnForBoss();  // gold for more scrolls while a wounded boss waits; false when it did not work out
    int mostLife_ = 0;  // since the buffs were cast: when it falls, the one that raised it is gone
    int bossBreaks_ = 0, poorHunts_ = 0;
    std::set<int> emptied_;  // hunting grounds without monsters left: none come back in the same game
    int skillHits_ = 0, plainHits_ = 0, killsAtTrip_ = 0;  // since the last trip to town
    int reviveDebt();  // what a dead mercenary costs to bring back, 0 when alive, never hired or not worth it now
    bool mercWorth(int price);
    int revivedAt_ = -100000000;  // frame of the last revival of the mercenary
    void train();

    // navigate.cpp
    LevelMap& map(int levelId);
    void openDoorways(Grid& grid);
    void see();  // merges the loaded rooms into the map of the level
    // Walks along the grid to the nearest cell that satisfies `goal`. Stops when the level changes, unless to `alsoIn`.
    bool follow(Grid& grid, const std::function<bool(Cell)>& goal, const std::function<bool()>& arrived, int flags,
                const std::set<int>& alsoIn = {});
    void stride(const Grid& grid, const std::vector<Cell>& path);  // one move order along the path
    void unstick(int stuckFrames);
    void walkInto(int next);  // through a border or stairs
    void crossBorder(int next);
    void useStairs(Cell near, int next, int warpClass = -1);
    bool levelRect(int levelId, int* x, int* y, int* w, int* h);
    void rideWaypoint(int to);
    BotObject reachWaypoint();
    bool hasWaypoint(int levelId);
    bool presetSpot(int type, int classId, Cell* out);

    // fight.cpp
    void fight(uint32_t monster);           // until it is dead or given up
    bool attack(const BotMonster& target);  // one attack or one step closer; false: no way to it
    void castBuffs();
    void raiseSkeletons();
    const std::map<int, int>& skillLevels();
    bool isHostile(const BotMonster& m);
    int castsWithin(int skill, int seconds) const;
    void cast(int skill, bool left, const BotMonster* target, Cell at);

    // town.cpp
    bool openPortalHome();
    bool drinkFromBelt(int kind, int alternative);
    BotMonster openNpc(int npc, int menu);
    void closeNpc(uint32_t npc);
    void makeRoomAtVendor(uint32_t npc);
    void sellAndRepair();
    bool buyGear(uint32_t smith);
    void buySupplies();
    int pocketMoney() const { return (act() >= 3 ? 3000 : 1500) + stats.repairCost; }  // what stays out of the stash
    void bankGold(bool shopping = false);
    void identifyGear();
    void wearBestGear();
    void moveToCursor(uint32_t item);
    void emptyCursor();
    void makeRoom(int w, int h);
    void tidyBackpack(int w, int h);
    void refillBelt();
    bool hasFreePortal();
    bool bossNear() const;  // one of the five act bosses is in view
    static bool inDangerAt(int l) { return l == kChaosSanctuary || l == kThroneOfDestruction || l == kArreatSummit; }
    bool inDanger() const;  // that, or a place whose packs hit nearly as hard
    void readyPortal();                                      // a scroll or a tome that is not empty
    int count(int kind);                                       // potions of a BotItemKind, or scroll charges, carried
    double wornScore(const BotItem& candidate, int* bodyLoc);  // of what the candidate would replace, and where
    bool putInBackpack(uint32_t item);
    void drinkQuestPotions();
    void hireOrReviveMercenary();

    const ClassBuild build_;
    int deadline_ = 0;                           // frame at which the current quest attempt gives up
    std::map<std::string, int> failures_;        // attempts that failed, by quest key
    std::string until_;                          // BOT_UNTIL: the quest to stop after
    std::map<int, LevelMap> maps_;               // of the current game, by level id
    std::set<std::pair<int, int>> closedLinks_;  // borders the current map does not have
    std::set<std::pair<int, int>> triedWarps_;   // positions of the stairs that led elsewhere (map reads missing)
    std::set<int> skippedWaypoints_;
    std::map<int, Cell> lastSeenAt_;  // town folk of the current game and act, by class
    std::set<uint32_t> givenUp_;  // monsters out of reach, until the next game
    std::map<uint32_t, bool> hostileCache_;
    std::set<uint32_t> uniques_;  // quests wait for some of these: their kind is never left alone
    std::map<int, int> killedClasses_;       // kills of the current game, by monster class
    std::map<int, std::vector<int>> casts_;  // frames of the last casts, by skill
    std::map<int, int> buffAt_;
    std::set<uint32_t> cursed_;
    std::map<int, int> levels_;  // usable skill levels, read every second
    int levelsAt_ = -1000, statsAt_ = -1000, seenAt_ = -1000;
    int leftSkill_ = -1, rightSkill_ = -1;
    int healthDrunkAt_ = -1000, manaDrunkAt_ = -1000, mercDrunkAt_ = -1000;
    int kills_ = 0, deaths_ = 0, games_ = 0, trips_ = 0, lastLevel_ = 0, pointAskedAt_ = -1000, askedSkill_ = -1, askedTimes_ = 0,
        askedPoints_ = 0, askedHave_ = 0;
    std::vector<int> refusedSkills_;
    std::set<uint32_t> refusedLoot_, refusedGear_;
    int lastTripAt_ = -100000, supplyCheckAt_ = -1000;
    bool shopped_ = false;  // looked at the goods of the smith in this game
    int setback_ = 0;  // character levels the hunting grounds are taken down by, after deaths
    std::map<int, int> unhurt_;  // monster classes nothing did any harm to, although they stood next to the character
    bool suppliesLow_ = false;
    int portalReadyAt_ = -1000;
    bool bossWasNear_ = false;
    int lastRetreatAt_ = -100000;
    std::map<uint32_t, int> barricadeBlows_;
    int homeBelow_ = 0;    // percent of life under which a fight is broken off for a walk home, 0 when not
    bool avoidFights_ = false;  // on that walk
    int trainTo_ = 0;  // back in an earlier act until this level, 0 when not
    int lifeBefore_ = 0, lifeLost_ = 0, lifeReadAt_ = -1000;  // what the last second cost
    bool busyInTown_ = false;  // a town trip is running: no second one inside it
};

// What main.cpp calls: reads the environment (see docs/CAMPAIGN.md) and plays.
int campaignMain(const ClassBuild& build);
