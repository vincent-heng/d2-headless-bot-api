// The campaign loop: one game per quest, until Baal is dead.
//
// Playing one quest per game keeps the bot simple: the save written when a game ends holds the quest record, the items and
// the waypoints, so a crash or a death costs one attempt, and a level too poor in monsters is replaced by a new map.
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <algorithm>

#include "bot.h"

namespace {
const int kQuestSeconds = 120 * 60;  // game time one attempt may take
const int kOptionalTries = 3;       // failures after which a quest the next act does not need is skipped
const int kGiveUpAfter = 40;        // failures of one required quest that end the program

const char* env(const char* name, const char* otherwise) {
    const char* v = getenv(name);
    return v && *v ? v : otherwise;
}
}  // namespace

void Bot::say(const char* topic, const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    const int s = frame / kSecond;
    printf("[%02d:%02d:%02d game %d act %d level %d clvl %d life %d/%d] %s: %s\n", s / 3600, s / 60 % 60, s % 60, games_, act(), level,
           me.level, me.life, me.maxlife, topic, text);
    fflush(stdout);
}

// ---- Time -------------------------------------------------------------------------------------------------------------

void Bot::look() {
    if (!bot_self(game, name, &me)) throw Failed{std::string("the character cannot be read: ") + bot_status_name(bot_last_error())};
    const int now = bot_level_id(game, name);
    if (now > 0 && now != level) {
        level = now;
        seenAt_ = -1000;
        givenUp_.clear();  // what was out of reach from there may not be from here
        char title[64] = "";
        bot_level_name(level, title, sizeof title);
        say("travel", "entered %s", title);
    }
    if (frame - lifeReadAt_ >= kSecond) lifeLost_ = std::max(0, lifeBefore_ - me.life), lifeBefore_ = me.life, lifeReadAt_ = frame;
    if (frame - statsAt_ >= 5) statsAt_ = frame, bot_stats(game, name, &stats);
    static BotMonster m[256];
    const int n = inTown() ? 0 : bot_monsters(game, name, 45, m, 256);
    hostiles.clear();
    for (int i = 0; i < n; i++)
        if (m[i].life > 0 && m[i].mode != 0 && m[i].mode != 12 && !givenUp_.count(m[i].id) && isHostile(m[i])) hostiles.push_back(m[i]);
    std::sort(hostiles.begin(), hostiles.end(),
              [&](const BotMonster& a, const BotMonster& b) { return distance(pos(), {a.x, a.y}) < distance(pos(), {b.x, b.y}); });
}

void Bot::tick() {
    const int before = bot_game_frame(game);
    int now = before;
    for (int i = 0; i < 2000 && now == before; i++) {
        hostTick();
        now = bot_game_frame(game);
    }
    if (now == before) throw Failed{"the game stands still"};
    frame += now - before;
    look();
    const int mode = bot_self_mode(game, name);
    if (hostiles.empty()) trail_.clear();
    else if (frame % 12 == 0 || me.life <= 0) {
        trail_.push_back("life " + std::to_string(me.life) + " mode " + std::to_string(mode) + " health " + std::to_string(count(BIK_HEALTH)) + ", " + around());
        if (trail_.size() > 10) trail_.pop_front();
    }
    if (me.life <= 0 || mode == 0 || mode == 17) {
        for (const std::string& t : trail_) say("death", "%s", t.c_str());
        throw Died{level};
    }
    if (deadline_ && frame > deadline_) throw Failed{"out of time for this attempt"};
    see();
    drink();
    spendPoints();
    if (me.level != lastLevel_) {
        if (lastLevel_) say("level", "character level %d", me.level), setback_ = std::max(0, setback_ - 2);
        lastLevel_ = me.level;
        refusedSkills_.clear();  // a new level may be what was missing
    }
}

std::string Bot::around() const {
    std::map<int, int> kinds;
    int close = 0;
    for (const BotMonster& m : hostiles) {
        const double away = distance({me.x, me.y}, {m.x, m.y});
        if (away < 30) kinds[m.type]++;
        close += away < 5;
    }
    std::string s = std::to_string(close) + " within reach; in view";
    for (const auto& [type, n] : kinds) s += " " + std::to_string(n) + "x" + std::to_string(type);
    return s;
}

void Bot::wait(int frames) {
    for (const int end = frame + frames; frame < end;) tick();
}

bool Bot::until(const std::function<bool()>& done, int timeout, const std::function<void()>& action, int every) {
    const int start = frame;
    int next = frame;
    while (!done()) {
        if (frame - start >= timeout) return false;
        if (action && frame >= next) {
            action();
            next = frame + every;
        }
        tick();
    }
    return true;
}

void Bot::drink() {
    if (inTown()) return;
    const int life = me.maxlife ? 100 * me.life / me.maxlife : 100, mana = stats.maxmana ? 100 * stats.mana / stats.maxmana : 100;
    if (life < 35 && frame - healthDrunkAt_ > kSecond) {
        if (drinkFromBelt(BIK_REJUV, BIK_HEALTH)) healthDrunkAt_ = frame;
    } else if (life < (inDanger() ? 75 : 60) && frame - healthDrunkAt_ > (inDanger() ? 1 : 3) * kSecond) {
        if (drinkFromBelt(BIK_HEALTH, BIK_REJUV)) healthDrunkAt_ = frame;
    }
    if (mana < 25 && hostileWithin(25) && frame - manaDrunkAt_ > 5 * kSecond && drinkFromBelt(BIK_MANA, BIK_MANA)) manaDrunkAt_ = frame;
    if (frame - mercDrunkAt_ < 8 * kSecond) return;
    mercDrunkAt_ = frame - 7 * kSecond;  // look again in a second
    BotMerc merc;
    if (bot_merc(game, name, &merc) != 1 || !merc.alive || merc.life * 100 >= merc.maxlife * 40) return;
    const std::vector<BotItem> held = items();
    if (std::count_if(held.begin(), held.end(), [](const BotItem& i) { return i.loc == BIL_BELT && i.kind == BIK_HEALTH; }) <= 3) return;
    for (const BotItem& i : held)
        if (i.loc == BIL_BELT && i.kind == BIK_HEALTH) {
            bot_use_potion_on_merc(i.id);
            mercDrunkAt_ = frame;
            return;
        }
}

// ---- Leveling ---------------------------------------------------------------------------------------------------------

// One packet at a time, never waiting: it runs inside tick().
void Bot::spendPoints() {
    if (frame - pointAskedAt_ < kSecond || (!stats.statPoints && !stats.skillPoints)) return;
    pointAskedAt_ = frame;
    const int stat = nextStat(build_.stats, [&](StatId s) {
        return s == STR ? stats.str : s == DEX ? stats.dex : s == VIT ? stats.vit : stats.ene;
    });
    if (stats.statPoints && stat >= 0) bot_stat_points(stat, 1), pointAskedAt_ = frame - kSecond + 5;
    if (!stats.skillPoints) return;
    BotSkill s[128];
    std::map<int, int> known;
    const int n = bot_skills(game, name, s, 128);
    for (int i = 0; i < n; i++) known[s[i].id] = s[i].level;
    const auto required = [](int skill) {
        BotSkillDesc d;
        return bot_skill_desc(skill, &d) && d.page > 0 ? skillRowLevel(d.row) : 0;
    };
    const int skill = nextSkill(build_.skills, known, me.level, required, refusedSkills_);
    if (skill < 0) return;
    const int have = known.count(skill) ? known[skill] : 0;
    const bool sameAsk = skill == askedSkill_ && stats.skillPoints == askedPoints_ && have == askedHave_;
    askedTimes_ = sameAsk ? askedTimes_ + 1 : 1;
    askedSkill_ = skill, askedPoints_ = stats.skillPoints, askedHave_ = have;
    if (askedTimes_ > 3) {
        say("level", "the server refuses a point in skill %d (a prerequisite is missing?)", skill);
        refusedSkills_.push_back(skill);
        return;
    }
    if (askedTimes_ == 1) say("level", "a point in skill %d", skill);
    bot_skill_point(skill);
}

void Bot::hunt(int wantedLevel) {
    // Each death sends the bot to an easier area, until it has gained levels again.
    const auto groundNow = [&] { return huntingGround(act(), std::max(1, me.level - setback_)); };
    const int ground = groundNow();
    say("plan", "hunting in level %d for character level %d", ground, wantedLevel);
    goTo(ground);
    clearLevel([&] { return me.level >= wantedLevel || groundNow() != ground; });
}

// Without potions and the gold for them every quest is lost: easy monsters first.
void Bot::earnGold() {
    // Back in act 1 with a level from a later act, the first area pays nothing.
    const int wanted = 800, ground = huntingGround(act(), act() == 1 ? std::min(11, std::max(1, me.level * 2 / 5)) : 1);
    say("plan", "out of supplies and gold: earning some in level %d", ground);
    // Near town, on foot: hurt, the bot walks back to the healer, who asks for nothing.
    for (int trip = 0; trip < 5 && stats.gold < wanted; trip++) {
        std::string why;
        homeBelow_ = 55;
        try {
            goTo(ground);
            clearLevel([&] { return stats.gold >= wanted; });
        } catch (const Failed& f) { why = f.why; }
        homeBelow_ = 0, avoidFights_ = true;
        if (!why.empty()) say("plan", "%s: home with %d gold", why.c_str(), stats.gold);
        goHome();
        avoidFights_ = false;
        townChores();
        if (count(BIK_HEALTH) >= 4 && hasFreePortal()) return;
    }
    if (stats.gold < wanted) setback_ = std::max(setback_, 4);  // too hard even so: an easier act
}

// A boss keeps its wounds as long as the game lasts, and the portal next to it stays open: out of scrolls, the bot earns
// the next ones outside the town gate, on foot, instead of starting over in a new game.
bool Bot::earnForBoss() {
    if (++bossBreaks_ > 12) return false;
    const int wanted = 5000;
    int ground = 0;
    // The easiest place that still has monsters.
    const auto nextGround = [&] {
        ground = 0;
        for (int l = 1; l < 60 && !ground; l++)
            if (const int g = huntingGround(act(), l); !emptied_.count(g) && (l == 1 || hasWaypoint(g))) ground = g;
        if (ground) say("plan", "a wounded boss, open seals or waves wait: earning %d gold in level %d", wanted, ground);
        return ground != 0;
    };
    if (!nextGround()) return false;
    // Earning may take hours of game time, and the fight still needs its own afterwards: the count of trips is the limit.
    const auto moreTime = [&] { deadline_ = std::max(deadline_, frame + 90 * 60 * kSecond); };
    for (int trip = 0; trip < 8; trip++) {
        std::string why;
        moreTime();
        homeBelow_ = 55;
        try {
            goTo(ground);
            clearLevel([&] { return stats.gold >= wanted; });
        } catch (const Failed& f) { why = f.why; }
        const bool cleared = why.empty();
        homeBelow_ = 0, avoidFights_ = true;
        say("plan", "home with %d gold%s%s", stats.gold, cleared ? "" : ": ", why.c_str());
        goHome();
        avoidFights_ = false;
        const bool rich = stats.gold >= wanted;
        townChores();
        const int scrolls = count(BIK_TP_TOME) + count(BIK_TP_SCROLL);
        moreTime();
        if (scrolls >= 8 || (rich && scrolls >= 2)) return true;
        if (!cleared) continue;
        emptied_.insert(ground);
        if (!nextGround()) return scrolls >= 2;
    }
    return hasFreePortal();
}

// Too weak and too poor for this act: the one before gives levels and gold with less danger.
void Bot::train() {
    const int kSavings = 3000 + reviveDebt(), ground = huntingGround(act(), std::max(1, me.level - setback_));
    say("plan", "training in level %d up to character level %d and %d gold", ground, trainTo_, kSavings);
    // Scrolls and potions are what a long boss fight runs out of: a full purse does as well as a level.
    const auto ready = [&] {
        const int gold = stats.gold + stats.goldBank;
        return gold >= kSavings && (me.level >= trainTo_ || gold >= kSavings + 12000);
    };
    if (!ready()) {
        goTo(ground);
        clearLevel(ready);
        goHome();
    }
    if (ready()) trainTo_ = 0;
}

// ---- Games ------------------------------------------------------------------------------------------------------------

bool Bot::questDone(const Quest& q) {
    if (q.id == kQuestStaff && has("hst")) return true;                          // its record changes only once the staff is in the orifice
    if (q.id == kQuestSummoner && !hasWaypoint(kCanyonOfTheMagi)) return false;  // the tombs cannot be reached otherwise
    return q.claim ? questState(q.id, kStateCompleted) : questGoal(q.id);
}

void Bot::beginGame() {
    game = hostGameName();
    name = hostCharName();
    level = 0;
    maps_.clear();
    lastSeenAt_.clear();
    closedLinks_.clear();
    triedWarps_.clear();
    skippedWaypoints_.clear();
    givenUp_.clear();
    hostileCache_.clear();
    uniques_.clear();
    killedClasses_.clear();
    unhurt_.clear();  // a few misses must not make the bot ignore that kind for good
    casts_.clear();
    hunting_ = false;
    bossBreaks_ = 0;
    emptied_.clear();
    barricadeBlows_.clear();
    buffAt_.clear();
    cursed_.clear();
    refusedLoot_.clear();
    refusedGear_.clear();
    levelsAt_ = statsAt_ = seenAt_ = healthDrunkAt_ = manaDrunkAt_ = mercDrunkAt_ = frame - 1000;
    leftSkill_ = rightSkill_ = -1;
    busyInTown_ = suppliesLow_ = shopped_ = avoidFights_ = false;
    homeBelow_ = 0;
    lastRetreatAt_ = -100000;
    lastTripAt_ = frame - 100000;
    deadline_ = frame + kQuestSeconds * kSecond;
    look();
}

void Bot::leaveGame(bool dead) {
    if (dead) {  // the save must hold a living character: back to town first
        for (int i = 0; i < 40 && bot_level_is_town(bot_level_id(game, name)) != 1; i++) {
            bot_respawn();
            for (int t = 0; t < 25; t++) hostTick();
        }
    }
    if (!hostLeave()) printf("[campaign] no save from the engine: the character is as it was before this game\n");
}

Bot::GameEnd Bot::playOneGame() {
    const uint32_t seed = (uint32_t)atoi(env("BOT_SEED", "12345")) + (uint32_t)games_++;
    if (!hostJoin(seed)) return NO_GAME;
    std::string key, why;
    bool dead = false;
    GameEnd end = PROGRESS;
    // Nothing may wait inside a catch block: the server's stack has its own exceptions, and the two must not interleave.
    try {
        beginGame();
        recoverCorpse();
        const auto done = [&](const Quest& q) { return questDone(q); };
        // An army tears down both doors of a cage at once, see breakPrisons().
        const auto skip = [&](const Quest& q) {
            return !q.required && until_ != q.key && (failures_[q.key] >= kOptionalTries || (build_.raiseSkeleton && q.key == std::string("barbarians")));
        };
        const Quest* q = nextQuest(act(), done, skip);
        if (q) key = q->key;
        std::string state;
        for (const Quest& x : questPlan())
            state += std::string(state.empty() ? "" : " ") + (questDone(x) ? "+" : skip(x) ? "x" : "-") + x.key;
        say("plan", "seed %u, quests %s", seed, state.c_str());
        std::string gear;
        for (const BotItem& i : items())
            if (i.loc == BIL_EQUIPPED)
                gear += std::string(" ") + i.code + (i.slot == 4 ? "(" + std::to_string(i.minDmg) + "-" + std::to_string(i.maxDmg) + ")" : "");
        int res[4] = {};
        bot_self_resists(game, name, res);
        say("gear", "strength %d, dexterity %d, resist fire %d cold %d lightning %d, worst durability %d%%, repair %d gold, wearing%s", stats.str,
            stats.dex, res[0], res[1], res[2], stats.minDurPct, stats.repairCost, gear.c_str());
        const std::vector<Quest>& plan = questPlan();
        const auto last = std::find_if(plan.begin(), plan.end(), [&](const Quest& x) { return until_ == x.key; });
        if (!q || (last != plan.end() && questDone(*last)))
            end = WON;
        else {
            townChores();
            hunting_ = true;
            const bool broke = (count(BIK_HEALTH) < 4 || !hasFreePortal()) && stats.gold + stats.goldBank < 500;
            if (setback_ >= 4 && (broke || (act() >= 4 && !trainTo_)) && act() > 1) {
                const int back = townOf(act() - 1);
                say("plan", "beaten too often here: back to level %d for a while", back);
                rideWaypoint(back);
                if (level != back) throw Failed{"the waypoint did not lead back to level " + std::to_string(back)};
                trainTo_ = std::max(trainTo_, me.level + 1), setback_ = 0;
                leaveGame(false);
                return PROGRESS;
            }
            if (trainTo_ && (broke ? q->act > act() : q->act == act() + 1)) {
                broke ? earnGold() : train();
                leaveGame(false);
                return PROGRESS;
            }
            if (q->act > act()) {  // the new act starts in a new game: the town folk do not answer in the one that travelled
                const int next = act() + 1;
                travelToAct(next);
                leaveGame(false);
                return PROGRESS;
            }
            if (broke) {
                earnGold();
                leaveGame(false);
                return PROGRESS;
            }
            // The last boss of an act takes many trips to town, and each one costs a scroll and potions.
            const bool big = q->required && (q->act >= 4 || key == "mephisto");
            const int debt = big && build_.caster ? reviveDebt() : 0;  // the others stand in front themselves
            if (big && (stats.gold + stats.goldBank < 5000 + debt || count(BIK_TP_TOME) + count(BIK_TP_SCROLL) < 4)) {
                const int ground = huntingGround(act(), std::max(1, me.level - 1 - setback_));
                say("plan", "saving up for %s in level %d", q->key, ground);
                goTo(ground);
                clearLevel([&] { return stats.gold + stats.goldBank >= 12000 + debt; });
                goHome();
                leaveGame(false);
                return PROGRESS;
            }
            // Beaten by a quest several times: come back stronger.
            const int wanted = q->minLevel + (q->required ? failures_[key] / 2 : 0);
            if (me.level < wanted) hunt(wanted);
            if (me.level >= wanted) {
                hunting_ = false;
                say("quest", "%s: attempt %d", q->key, failures_[key] + 1);
                runQuest(*q);
                if (!questDone(*q)) throw Failed{"every step was played but the quest record does not show it done"};
                say("quest", "%s: done, %d monsters killed, %d deaths so far", q->key, kills_, deaths_);
                failures_.erase(key);
            }
        }
    } catch (const Failed& f) { end = FAILED, why = f.why; } catch (const Died& d) {
        end = FAILED, dead = true, why = "died in level " + std::to_string(d.level);
    }
    if (end == FAILED) {
        if (key.empty()) key = "start";
        deaths_ += dead;
        if (hunting_ && !dead) {  // says nothing about the quest: the next game goes on with what was earned
            say("plan", "hunting is over: %s", why.c_str());
            if (why == kNoPortals && ++poorHunts_ % 2 == 0) setback_ = std::min(setback_ + 2, 8);
            leaveGame(false);
            return PROGRESS;
        }
        if (dead) setback_ = std::min(setback_ + 2, 8);
        if (why == kNoPortals) setback_ = std::min(setback_ + 1, 8);
        say("FAILED", "%s: %s (failure %d)", key.c_str(), why.c_str(), ++failures_[key]);
    }
    leaveGame(dead);
    return end;
}

int Bot::play() {
    until_ = env("BOT_UNTIL", "");
    const double hours = atof(env("BOT_HOURS", "0"));
    const time_t start = time(nullptr);
    for (int refusals = 0;;) {
        const GameEnd end = playOneGame();
        if (end == WON) {
            printf("[campaign] %s: finished in %d games, %d deaths\n", build_.name, games_, deaths_);
            return 0;
        }
        refusals = end == NO_GAME ? refusals + 1 : 0;
        const auto worst =
            std::max_element(failures_.begin(), failures_.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        if (refusals >= 5 || (worst != failures_.end() && worst->second >= kGiveUpAfter)) {
            printf("[campaign] giving up: %s\n", refusals ? "no game could be joined" : ("too many failures of " + worst->first).c_str());
            return 1;
        }
        if (hours > 0 && difftime(time(nullptr), start) > hours * 3600) {
            printf("[campaign] BOT_HOURS is over; run again to go on from here\n");
            return 3;
        }
    }
}

int campaignMain(const ClassBuild& build) {
    const std::string fallback = std::string("saves/") + build.name + ".d2s";
    HostConfig cfg;
    cfg.dataDir = env("D2_MPQ_DIR", "");
    cfg.savePath = env("BOT_D2S", fallback.c_str());
    cfg.progressPath = env("BOT_PROGRESS", "");
    cfg.port = atoi(env("BOT_PORT", "4123"));
    cfg.fps = atoi(env("BOT_FPS", "0"));
    cfg.pumpMs = atoi(env("BOT_PUMP_MS", "0"));
    if (cfg.dataDir.empty()) {
        fprintf(stderr, "set D2_MPQ_DIR to your own Diablo II 1.14d folder (the MPQ files)\n");
        return 2;
    }
    const std::string until = env("BOT_UNTIL", "");
    const std::vector<Quest>& plan = questPlan();
    if (!until.empty() && std::none_of(plan.begin(), plan.end(), [&](const Quest& q) { return until == q.key; })) {
        fprintf(stderr, "BOT_UNTIL=%s is not a quest; they are:", until.c_str());
        for (const Quest& q : plan) fprintf(stderr, " %s", q.key);
        fprintf(stderr, "\n");
        return 2;
    }
    static Bot* bot = new Bot(build);  // never destroyed: the server may stop while the bot's stack is still inside a verb
    return runHost(cfg, [] { return bot->play(); });
}
