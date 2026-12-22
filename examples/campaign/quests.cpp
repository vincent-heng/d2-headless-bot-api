// The quests, step by step, act by act.
//
// Each step looks at what is already done (the quest record, the items held) before it acts, so a quest cut short by a death
// goes on from there in the next game. The numbers given to talk() are dialogue lines: a player's client reports each line it
// has shown (packet 0x31), and that report is what moves a quest forward on the server. Sources: docs/API_NOTES.md.
#include <algorithm>

#include "bot.h"

// ---- Finding and using things ----------------------------------------------------------------------------------------------

bool Bot::findObject(int classId, BotObject* out) {
    static BotObject o[256];
    const int n = bot_objects(game, name, 200, o, 256);
    const BotObject* best = nullptr;
    for (int i = 0; i < n; i++)
        if (o[i].classId == classId && (!best || distance(pos(), {o[i].x, o[i].y}) < distance(pos(), {best->x, best->y}))) best = &o[i];
    if (best && out) *out = *best;
    return best != nullptr;
}

bool Bot::findMonster(int classId, BotMonster* out) {
    static BotMonster m[256];
    const int n = bot_monsters(game, name, 200, m, 256);
    const BotMonster* best = nullptr;
    for (int i = 0; i < n; i++)
        if (m[i].type == classId && (!best || distance(pos(), {m[i].x, m[i].y}) < distance(pos(), {best->x, best->y}))) best = &m[i];
    if (best && out) *out = *best;
    if (best && inTown()) lastSeenAt_[classId] = {best->x, best->y};
    return best != nullptr;
}

BotObject Bot::reachObject(int classId, int within) {
    BotObject o = {};
    Cell spot;
    if (!findObject(classId, &o) && presetSpot(BOT_UNIT_OBJECT, classId, &spot)) walkTo(spot, 10);
    if (!findObject(classId, &o) && !search([&] { return findObject(classId, &o); }))
        throw Failed{"object class " + std::to_string(classId) + " not found in level " + std::to_string(level)};
    // Altars and portals are often blocked cells with little room around: close is good enough, the server walks the rest.
    for (const int range : {within, within + 4, within + 10})
        if (walkTo({o.x, o.y}, range)) return o;
    throw Failed{"no way to object class " + std::to_string(classId)};
}

BotMonster Bot::reachMonster(int classId, int within) {
    BotMonster m = {};
    Cell spot;
    if (!findMonster(classId, &m) && presetSpot(BOT_UNIT_MONSTER, classId, &spot)) walkTo(spot, 15);
    // Town folk stroll about, and some move house as the story goes on: where they were last is only a first guess.
    const auto last = lastSeenAt_.find(classId);
    if (!findMonster(classId, &m) && last != lastSeenAt_.end()) walkTo(last->second, 15);
    if (!findMonster(classId, &m) && !search([&] { return findMonster(classId, &m); }))
        throw Failed{"NPC " + std::to_string(classId) + " not found in level " + std::to_string(level)};
    for (int i = 0; i < 4 && distance(pos(), {m.x, m.y}) > within; i++) {
        walkTo({m.x, m.y}, within);
        findMonster(classId, &m);
    }
    return m;
}

void Bot::useObject(int classId, const std::function<bool()>& done, int tries) {
    BotObject o = reachObject(classId);
    const auto changed = [&] {
        BotObject now;
        // Out of view is not gone: a trip to town may lie in between.
        return findObject(classId, &now) ? now.mode != o.mode : distance(pos(), {o.x, o.y}) < 15;
    };
    if (!done && o.mode != 0) return;  // used before
    for (int i = 0; i < tries; i++) {
        if (hostileWithin(12)) clear(15), reachObject(classId);
        if (distance(pos(), {o.x, o.y}) > 12) reachObject(classId);
        BotObject now;  // after a trip to town the same object has another id
        if (findObject(classId, &now)) o.id = now.id;
        bot_interact(BOT_UNIT_OBJECT, o.id);
        if (until(done ? done : changed, 2 * kSecond)) return;
        if (i % 3 != 2) continue;
        // The own summons may stand in front of it: they follow a few steps away and back.
        static const int kDirections[8][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
        for (int k = 0; k < 8; k++) {
            const int* d = kDirections[(i / 3 * 3 + k) % 8];
            const Cell aside{o.x + d[0] * 9, o.y + d[1] * 9};
            if (map(level).grid.roomy(aside) && map(level).grid.clearLine(aside, {o.x + d[0] * 4, o.y + d[1] * 4})) {
                walkTo(aside, 2);
                break;
            }
        }
        // Right next to it the click often does nothing: from there the server walks the character up itself.
        if (i % 6 == 5) reachObject(classId, 2);
    }
    throw Failed{"object class " + std::to_string(classId) + " does not react"};
}

bool Bot::has(const char* itemCode, BotItem* out) {
    for (const BotItem& i : items())
        if (std::string(i.code) == itemCode && i.loc != BIL_OTHER) {
            if (out) *out = i;
            return true;
        }
    return false;
}

void Bot::pickUp(const char* itemCode) {
    const auto lying = [&](BotGroundItem* out) {
        static BotGroundItem g[128];
        const int n = bot_ground_items(game, name, 200, g, 128);
        for (int i = 0; i < n; i++)
            if (std::string(g[i].code) == itemCode) return *out = g[i], true;
        return false;
    };
    BotGroundItem item = {};
    if (!until([&] { return has(itemCode) || lying(&item); }, 8 * kSecond))
        throw Failed{std::string("quest item ") + itemCode + " did not drop"};
    for (int i = 0; i < 6 && !has(itemCode) && lying(&item); i++) {
        if (hostileWithin(12)) clear(15);
        makeRoom(item.w, item.h);
        walkTo({item.x, item.y}, i % 2 ? 2 : 5);
        until([&] { return has(itemCode); }, 3 * kSecond, [&] { bot_pickup_item(item.id); });
    }
    if (!has(itemCode)) {
        std::string held;
        for (const BotItem& i : items())
            if (i.loc == BIL_INVENTORY && i.page == 0)
                held += std::string(" ") + i.code + "@" + std::to_string(i.x) + "," + std::to_string(i.y);
        say("quest", "%s (%dx%d) lies at (%d,%d), I stand at (%d,%d) with%s", itemCode, item.w, item.h, item.x, item.y, me.x, me.y, held.c_str());
        throw Failed{std::string("quest item ") + itemCode + " could not be picked up (backpack full?)"};
    }
    say("quest", "got %s", itemCode);
}

void Bot::fetch(int levelId, int objectClass, const char* itemCode) {
    if (has(itemCode)) return;
    goTo(levelId);
    useObject(objectClass);
    pickUp(itemCode);
}

void Bot::useItem(const char* itemCode) {
    BotItem item;
    if (!has(itemCode, &item)) return;
    if (!until([&] { return !has(itemCode); }, 4 * kSecond, [&] { bot_use_item_at(item.id, me.x, me.y); }))
        say("quest", "%s was not used up", itemCode);
}

void Bot::talk(int npc, int message) {
    if (npc != kTyrael) goHome();  // everyone else lives in town; a hunt may have ended far from it
    const BotMonster m = openNpc(npc, 0);
    bot_npc_dialog(m.id, message);
    wait(20);
    closeNpc(m.id);
}

void Bot::talk(int npc, int message, const std::function<bool()>& done) {
    for (int i = 0; i < 5; i++) {
        if (done()) return;
        talk(npc, message);
        if (until(done, kSecond)) return;
    }
    throw Failed{"line " + std::to_string(message) + " of NPC " + std::to_string(npc) + " had no effect"};
}

bool Bot::questGoal(int quest) {
    return questState(quest, kStateCompleted) || questState(quest, kStateRewardAwaits) || questState(quest, kStateJustCompleted);
}

void Bot::needGoal(int quest) {
    if (!until([&] { return questGoal(quest); }, 10 * kSecond)) throw Failed{"quest " + std::to_string(quest) + " was not credited"};
}

// Horadric Cube: open it, put everything in, press the button, take the result out, close it (an open cube blocks portals).
void Bot::transmute(const std::vector<const char*>& in, const char* out) {
    BotItem cube, item;
    if (!has("box", &cube)) throw Failed{"no Horadric Cube"};
    makeRoom(2, 4);  // for the result
    bot_use_item_at(cube.id, me.x, me.y);
    wait(10);
    const auto inCube = [&](const char* code) { return has(code, &item) && item.loc != BIL_CURSOR && item.page == 3; };
    for (const char* code : in) {
        if (!has(code, &item)) throw Failed{std::string("missing for the cube: ") + code};
        if (inCube(code)) continue;
        moveToCursor(item.id);
        bot_item_to_cube(item.id, cube.id);
        if (!until([&] { return inCube(code); }, 2 * kSecond)) throw Failed{std::string("not accepted by the cube: ") + code};
    }
    bot_click_button(BOT_BUTTON_CUBE_TRANSMUTE, 0);
    const bool made = until([&] { return has(out, &item); }, 2 * kSecond);
    if (made) {
        moveToCursor(item.id);
        putInBackpack(item.id);
    }
    bot_click_button(BOT_BUTTON_CUBE_CLOSE, 0);
    wait(10);
    if (!made) throw Failed{std::string("the cube did not make ") + out};
    emptyCursor();
    say("quest", "made %s in the cube", out);
}

void Bot::holdWeapon(const char* itemCode) {
    BotItem item;
    if (!has(itemCode, &item)) throw Failed{std::string("no ") + itemCode + " to hold"};
    if (item.loc == BIL_EQUIPPED) return;
    const std::vector<BotItem> held = items();
    const bool armed = std::any_of(held.begin(), held.end(), [](const BotItem& i) { return i.loc == BIL_EQUIPPED && i.bodyLoc == 4; });
    if (item.twoHanded)
        for (const BotItem& i : held)
            if (i.loc == BIL_EQUIPPED && i.bodyLoc == 5) moveToCursor(i.id), emptyCursor();
    moveToCursor(item.id);
    armed ? bot_swap_equipped(item.id, 4) : bot_equip(item.id, 4);
    if (!until([&] { return has(itemCode, &item) && item.loc == BIL_EQUIPPED; }, 2 * kSecond))
        throw Failed{std::string(itemCode) + " cannot be held (strength or dexterity too low?)"};
    emptyCursor();
    levelsAt_ = -1000;  // other skills may be usable now
}

// ---- From act to act --------------------------------------------------------------------------------------------------------------

void Bot::travelToAct(int target) {
    while (act() < target) {
        const int from = act();
        const auto moved = [&] { return act() > from; };
        // An NPC takes the character along: its dialogue line first, then the first entry of its menu.
        const auto sail = [&](int npc, int message) {
            for (int i = 0; i < 4 && !moved(); i++) {
                if (message) talk(npc, message);
                const BotMonster m = openNpc(npc, 0);
                bot_npc_menu(m.id, 0, 0);
                if (!until(moved, 5 * kSecond)) closeNpc(m.id);
            }
        };
        say("travel", "leaving act %d", from);
        if (hasWaypoint(townOf(from + 1))) {  // been there before
            goHome();
            rideWaypoint(townOf(from + 1));
            if (moved()) {
                maps_.clear();
                lastSeenAt_.clear();
                wait(2 * kSecond);
                continue;
            }
        }
        if (from != 3) goHome();
        if (from == 1) sail(kWarriv, 183);
        if (from == 2) sail(kMeshif, 0);
        if (from == 3) {
            goTo(kDurance3);
            if (!findObject(kObjAct4Portal, nullptr)) kill(kMephisto);
            takePortal(kObjAct4Portal, kPandemoniumFortress);
        }
        if (from == 4) sail(kTyraelAct4, 0);
        if (!moved()) throw Failed{"act " + std::to_string(from + 1) + " was not reached"};
        maps_.clear();
        lastSeenAt_.clear();
        wait(2 * kSecond);
    }
}

void Bot::runQuest(const Quest& q) {
    const std::string key = q.key;
    if (!(q.act == 1 ? actOne(key) : q.act == 2 ? actTwo(key) : q.act == 3 ? actThree(key) : q.act == 4 ? actFour(key) : actFive(key)))
        throw Failed{"no steps for quest " + key};
}

// ---- Act 1 -------------------------------------------------------------------------------------------------------------------------

// The five stones answer in the order written on the deciphered scroll, new in every game. A wrong stone does nothing, so
// trying them round after round lights them all within five rounds.
void Bot::lightCairnStones() {
    BotObject o;
    const auto portal = [&] { return findObject(kObjPermanentPortal, nullptr); };
    reachObject(kObjCairnStoneFirst, 8);
    for (int round = 0; round < 7 && !portal(); round++)
        for (int stone = kObjCairnStoneFirst; stone <= kObjCairnStoneLast; stone++) {
            if (hostileWithin(12)) clear(15);
            if (!findObject(stone, &o) || o.mode != 0) continue;
            walkTo({o.x, o.y}, 4);
            bot_interact(BOT_UNIT_OBJECT, o.id);
            if (until([&] { return findObject(stone, &o) && o.mode != 0; }, kSecond * 3 / 2)) say("quest", "stone %d lit", stone);
        }
    if (!until(portal, 20 * kSecond)) throw Failed{"the portal to Tristram did not open"};
}

bool Bot::actOne(const std::string& quest) {
    const auto completed = [&](int id) { return [this, id] { return questState(id, kStateCompleted); }; };
    if (quest == "den") {
        if (!questGoal(kQuestDen)) {
            goTo(kDenOfEvil);
            clearLevel([&] { return questGoal(kQuestDen); });
            needGoal(kQuestDen);
        }
        goHome();
        talk(kAkara, 76, completed(kQuestDen));
    } else if (quest == "raven") {
        if (!questGoal(kQuestBloodRaven)) {
            talk(kKashya, 81);
            goTo(kBurialGrounds);
            kill(kBloodRaven);
            needGoal(kQuestBloodRaven);
        }
        goHome();
        talk(kKashya, 92, completed(kQuestBloodRaven));
    } else if (quest == "cain") {
        const int kStonesKnown = 4;  // record bit: the scroll was read by Akara
        if (!questGoal(kQuestCain)) {
            if (!has("bkd") && !questState(kQuestCain, kStonesKnown)) {
                if (!has("bks")) {
                    talk(kAkara, 97);
                    fetch(kDarkWood, kObjInifussTree, "bks");
                    goHome();
                }
                talk(kAkara, 112, [&] { return has("bkd"); });
            }
            goTo(kStonyField);
            lightCairnStones();
            takePortal(kObjPermanentPortal, kTristram);
            useObject(kObjCainGibbet, [&] { return questGoal(kQuestCain); });
        }
        goHome();
        talk(kAkara, 118, completed(kQuestCain));
    } else if (quest == "countess") {
        goTo(kTowerCellar5);
        kill(kCountess, true);
        loot(25);
        needGoal(kQuestCountess);
    } else if (quest == "malus") {
        fetch(kBarracks, kObjMalus, "hdm");
        goHome();
        talk(kCharsi, 163, [&] { return questGoal(kQuestMalus); });
    } else if (quest == "andariel") {
        goTo(kCatacombs4);
        kill(kAndariel);
        needGoal(kQuestAndariel);
        loot(25);
    } else
        return false;
    return true;
}

// ---- Act 2 -------------------------------------------------------------------------------------------------------------------------

void Bot::openDurielsLair() {
    const int tomb = bot_staff_tomb(game, name);
    if (tomb < kTombFirst || tomb > kTombLast) throw Failed{"the tomb of Tal Rasha is not known"};
    goTo(kCanyonOfTheMagi);
    goTo(tomb);
    const BotObject orifice = reachObject(kObjStaffOrifice);
    clear(20);
    BotItem staff;
    const auto portal = [&] { return findObject(kObjDurielPortal, nullptr); };
    if (!portal() && has("hst", &staff)) {
        reachObject(kObjStaffOrifice);
        // Operated first, with the staff still in the bags; then the staff on the cursor and the packet of its own.
        until(
            [&] {
                BotObject now;
                return findObject(kObjStaffOrifice, &now) && now.mode != 0;
            },
            5 * kSecond, [&] { bot_interact(BOT_UNIT_OBJECT, orifice.id); });
        moveToCursor(staff.id);
        if (!until([&] { return !has("hst"); }, 6 * kSecond, [&] { bot_staff_in_orifice(orifice.id, staff.id, 3); }))
            throw Failed{"the orifice does not take the staff"};
        say("quest", "the staff is in the orifice");
    }
    if (!until(portal, 30 * kSecond)) throw Failed{"the way to Duriel's lair did not open"};
}

bool Bot::actTwo(const std::string& quest) {
    const auto completed = [&](int id) { return [this, id] { return questState(id, kStateCompleted); }; };
    if (quest == "radament") {
        if (!questGoal(kQuestRadament)) {
            talk(kAtma, 304);
            goTo(kSewers3);
            kill(kRadament);
            pickUp("ass");
            useItem("ass");
            needGoal(kQuestRadament);
        }
        goHome();
        talk(kAtma, 334, completed(kQuestRadament));
    } else if (quest == "staff") {
        fetch(kHallsOfTheDead3, kObjCubeChest, "box");
        fetch(kMaggotLair3, kObjStaffChest, "msf");
        fetch(kClawViper2, kObjViperAltar, "vip");
        goHome();
        transmute({"msf", "vip"}, "hst");
    } else if (quest == "summoner") {
        if (!hasWaypoint(kArcaneSanctuary)) {
            goHome();
            talk(kDrognan, 373);  // then Jerhyn: the palace guards let the character pass
            talk(kJerhyn, 377);
        }
        goTo(kArcaneSanctuary);
        if (!questGoal(kQuestSummoner)) kill(kSummoner);
        useObject(kObjJournal, [&] { return questGoal(kQuestSummoner); });
        // Reading the journal shows a line too, and the report of that line, next to the journal, opens the portal.
        const uint32_t journal = reachObject(kObjJournal).id;
        const auto portal = [&] { return findObject(kObjPermanentPortal, nullptr); };
        const auto turnThePage = [&] {
            bot_interact(BOT_UNIT_OBJECT, journal);
            wait(10);
            bot_npc_dialog(journal, 396);
        };
        if (!until(portal, 20 * kSecond, turnThePage, 3 * kSecond)) throw Failed{"the journal did not open the portal to the Canyon"};
        takePortal(kObjPermanentPortal, kCanyonOfTheMagi);
        takeWaypointOf(kCanyonOfTheMagi);
    } else if (quest == "duriel") {
        // Tyrael opens the way out of the tomb; then Jerhyn and Meshif must hear of it before the ship sails.
        const auto tellTheTown = [&] {
            goHome();
            talk(kJerhyn, 442);
            talk(kMeshif, 450);
            return questState(kQuestDuriel, kStateCompleted);
        };
        if (questGoal(kQuestDuriel) && tellTheTown()) return true;
        openDurielsLair();
        takePortal(kObjDurielPortal, kDurielsLair);
        kill(kDuriel);
        loot(25);
        talk(kTyrael, 302);
        for (int i = 0; i < 3; i++)
            if (tellTheTown()) return true;
        throw Failed{"Jerhyn and Meshif do not credit Duriel's death"};
    } else
        return false;
    return true;
}

// ---- Act 3 -------------------------------------------------------------------------------------------------------------------------

bool Bot::actThree(const std::string& quest) {
    const auto completed = [&](int id) { return [this, id] { return questState(id, kStateCompleted); }; };
    if (quest == "lamesen") {
        if (!questGoal(kQuestLamEsen)) {
            talk(kAlkor, 549);
            fetch(kRuinedTemple, kObjTomeStand, "bbb");
            goHome();
        }
        talk(kAlkor, 564, completed(kQuestLamEsen));
    } else if (quest == "gidbinn") {
        const int kGivenToOrmus = 6;  // record bit
        if (!questState(kQuestGidbinn, kGivenToOrmus)) {
            talk(kHratli, 571);
            if (!has("g33")) {
                goTo(kFlayerJungle);
                useObject(kObjGidbinnAltar);
                BotMonster chief;  // comes some seconds later, with a pack: the blade drops from him
                until([&] { return findMonster(kGidbinnChief, &chief); }, 20 * kSecond);
                kill(kGidbinnChief, true);
                pickUp("g33");
            }
            goHome();
            talk(kOrmus, 587, [&] { return !has("g33"); });
        }
        talk(kAsheara, 589);
        talk(kOrmus, 593, completed(kQuestGidbinn));
    } else if (quest == "khalim") {
        if (!has("qf2")) {
            fetch(kSpiderCavern, kObjEyeChest, "qey");
            if (!has("qhr")) {
                goTo(kKurastSewers1);
                useObject(kObjSewerLever);  // opens the stairs down
                wait(3 * kSecond);
            }
            fetch(kKurastSewers2, kObjHeartChest, "qhr");
            fetch(kFlayerDungeon3, kObjBrainChest, "qbr");
            if (!has("qf1")) {
                goTo(kTravincal);
                BotGroundItem g[128];
                clearLevel([&] {
                    const int n = bot_ground_items(game, name, 100, g, 128);
                    return has("qf1") ||
                           std::any_of(g, g + std::max(n, 0), [](const BotGroundItem& x) { return std::string(x.code) == "qf1"; });
                });
                pickUp("qf1");
            }
            goHome();
            transmute({"qey", "qhr", "qbr", "qf1"}, "qf2");
        }
        goTo(kTravincal);
        reachObject(kObjCompellingOrb);
        clear(20);
        holdWeapon("qf2");
        useObject(kObjCompellingOrb, [&] { return questGoal(kQuestKhalim); });
        wearBestGear();
    } else if (quest == "mephisto") {
        goTo(kDurance3);
        kill(kMephisto);
        needGoal(kQuestMephisto);
        loot(25);
        travelToAct(4);  // now: his portal is the only way, and he is alive again in the next game
    } else
        return false;
    return true;
}

// ---- Act 4 -------------------------------------------------------------------------------------------------------------------------

void Bot::forge() {
    goTo(kRiverOfFlame);
    kill(kHephasto);
    pickUp("hfh");
    reachObject(kObjHellforge);
    clear(20);
    // The soulstone first, then blows with the hammer in hand.
    useObject(kObjHellforge, [&] { return !has("mss"); });
    holdWeapon("hfh");
    wait(2 * kSecond);
    useObject(kObjHellforge, [&] { return questGoal(kQuestHellforge); });
    wait(12 * kSecond);  // gems and runes fall one after the other
    loot(20);
    wearBestGear();
}

bool Bot::actFour(const std::string& quest) {
    const auto completed = [&](int id) { return [this, id] { return questState(id, kStateCompleted); }; };
    if (quest == "izual") {
        if (!questGoal(kQuestIzual)) {
            goTo(kPlainsOfDespair);
            kill(kIzual);
            needGoal(kQuestIzual);
        }
        goHome();
        talk(kTyraelAct4, 676, completed(kQuestIzual));
    } else if (quest == "hellforge") {
        if (!questGoal(kQuestHellforge)) {
            talk(kCainAct4, 679, [&] { return has("mss"); });
            forge();
        }
        goHome();
        talk(kCainAct4, 680, completed(kQuestHellforge));
    } else if (quest == "diablo") {
        goTo(kChaosSanctuary);
        for (int seal = kObjSealFirst; seal <= kObjSealLast; seal++) {
            // Its guardians are the hardest packs of the act, and some appear right at the seal: the fight is some way
            // back from it, next to an open portal.
            Cell spot;
            const bool known = presetSpot(BOT_UNIT_OBJECT, seal, &spot);
            if (known) walkTo(spot, 24);
            const Cell back = pos();
            reachObject(seal);
            clear(20);
            if (known) walkTo(back, 4), restForMana(75), castBuffs(), readyPortal();
            useObject(seal, nullptr, 30);
            deadline_ = std::max(deadline_, frame + 60 * 60 * kSecond);  // nobody leaves with seals open
            if (known) walkTo(back, 4, QUIET);
            say("quest", "seal %d is open", seal);
            // Diablo comes only when the guardians of all the seals are dead: a trip to town in between must not leave one alive.
            for (int i = 0; i < 12; i++) {
                const int tripsBefore = trips_;
                wait(3 * kSecond);  // they appear
                givenUp_.clear();
                clear(35);
                if (!known || (trips_ == tripsBefore && distance(pos(), back) < 20)) break;
                walkTo(back, 6);
            }
        }
        // Diablo appears at the star in the middle a while after the last seal guardian is dead.
        BotMonster diablo;
        const auto here = [&] { return findMonster(kDiablo, &diablo); };
        for (int i = 0; i < 30 && !here(); i++) clear(35), wait(kSecond);
        if (!here()) {  // a guardian is left somewhere
            givenUp_.clear();
            map(level).seen = SeenMap(map(level).grid);
            clearLevel(here);
        }
        kill(kDiablo);
        needGoal(kQuestDiablo);
        loot(25);
    } else
        return false;
    return true;
}

// ---- Act 5 -------------------------------------------------------------------------------------------------------------------------

// The cage doors are monsters that do nothing: they fall to plain blows.
// Two doors stand in the same place at each cage, and the engine counts five freed prisoners for each door that falls: only one
// may, or the count never fits and the quest is lost in that game. (Its list of prisoners holds 15 and is written without a check:
// four doors or more damage the memory of the server, which stops then or when the game closes.)
void Bot::breakPrisons() {
    std::set<uint32_t> broken;
    std::vector<Cell> opened;
    const auto isOpen = [&](const BotMonster& m) {
        return std::any_of(opened.begin(), opened.end(), [&](Cell c) { return distance(c, {m.x, m.y}) < 5; });
    };
    const auto freed = [&] { return questGoal(kQuestBarbarians); };
    BotMonster door = {};
    const auto standing = [&] {
        static BotMonster m[256];
        const int n = bot_monsters(game, name, 100, m, 256);
        for (int i = 0; i < n; i++)
            if (m[i].type == kPrisonDoor && m[i].life > 0 && m[i].mode != 0 && m[i].mode != 12 && !broken.count(m[i].id) && !isOpen(m[i]))
                return door = m[i], true;
        return false;
    };
    for (int guard = 0; guard < 20 && !freed(); guard++) {
        if (!explore([&] { return freed() || standing(); })) break;
        if (freed()) return;
        walkTo({door.x, door.y}, 5);
        clear(20);
        walkTo({door.x, door.y}, 4);
        const uint32_t id = door.id;
        useLeft(0);
        const bool down = until(
            [&] {
                static BotMonster m[256];
                const int n = bot_monsters(game, name, 60, m, 256);
                return std::none_of(m, m + std::max(n, 0),
                                    [&](const BotMonster& x) { return x.id == id && x.life > 0 && x.mode != 0 && x.mode != 12; });
            },
            60 * kSecond, [&] { bot_attack_unit(id); }, 15);
        if (down) {
            say("quest", "the prison door at (%d,%d) is down", door.x, door.y);
            // The freed count once their portal is open, and they open it only with a player nearby.
            const Cell cage{door.x, door.y};
            const auto portal = [&] {
                BotObject o[64];
                const int n = bot_objects(game, name, 30, o, 64);
                return std::any_of(o, o + std::max(n, 0), [&](const BotObject& x) { return x.classId == kObjPrisonersPortal && distance(cage, {x.x, x.y}) < 20; });
            };
            for (int i = 0; i < 6 && !freed() && !portal(); i++) {
                clear(15);
                if (level != kFrigidHighlands && level != kArreatPlateau) break;
                walkTo(cage, 4);
                until([&] { return freed() || portal(); }, 5 * kSecond);
            }
            if (!freed() && !portal()) say("quest", "no portal for the prisoners there");
            opened.push_back(cage);
            static BotMonster m[256];
            const int n = bot_monsters(game, name, 60, m, 256);
            const auto fallen = std::count_if(m, m + std::max(n, 0), [&](const BotMonster& x) {
                return x.type == kPrisonDoor && distance(cage, {x.x, x.y}) < 5 && (x.life <= 0 || x.mode == 0 || x.mode == 12);
            });
            if (fallen > 1 && !freed()) throw Failed{"both doors of a cage fell, the quest cannot be credited in this game"};
        }
        else say("quest", "the prison door at (%d,%d) holds, life %d, I stand at (%d,%d)", door.x, door.y, door.life, me.x, me.y);
        broken.insert(id);
    }
}

// Baal sits on his throne and sends five waves, each when the one before is dead. Then he leaves through a portal.
void Bot::surviveThrone() {
    BotMonster baal;
    Cell seat;
    const auto portal = [&] { return findObject(kObjWorldstonePortal, nullptr); };
    if (portal() && !findMonster(kBaalOnThrone, &baal)) return;
    if (!findMonster(kBaalOnThrone, &baal) && !explore([&] { return findMonster(kBaalOnThrone, &baal); }, FIGHT))
        throw Failed{"Baal is not on his throne"};
    seat = {baal.x, baal.y};
    map(level).seen = SeenMap(map(level).grid);
    int quietSince = frame, waves = 0;
    int foughtAt = -100000, killsBefore = kills_, killedAt = frame;  // a wave starts after a quiet moment
    // Out of view is not gone: after a trip to town the way back to the throne is long.
    const auto gone = [&] { return level == kThroneOfDestruction && distance(pos(), seat) < 30 && !findMonster(kBaalOnThrone, nullptr); };
    for (int walks = 0; !gone() && walks < 40;) {
        if (needsTown()) townTrip("between two waves");
        if (hostileWithin(45)) {
            if (frame - foughtAt > 8 * kSecond)
                say("quest", "wave %d, class %d first, %.0f cells away", ++waves, hostiles[0].type, distance(pos(), {hostiles[0].x, hostiles[0].y})),
                    walks = 0;
            // A slow fighter needs many trips to town here: as long as things die, the attempt goes on.
            if (kills_ != killsBefore && waves < 30) deadline_ = std::max(deadline_, frame + 30 * 60 * kSecond);
            clear(45);
            loot(15);
            foughtAt = frame;
            if (kills_ != killsBefore) killsBefore = kills_, killedAt = frame;
            if (frame - killedAt < 90 * kSecond) {
                quietSince = frame;
                continue;
            }
            // It comes and goes and nothing dies: look for it from another side, below.
            say("quest", "nothing killed for a while, class %d still around", hostiles.empty() ? -1 : hostiles[0].type);
            killedAt = frame, quietSince = -100000;
        }
        if (distance(pos(), seat) > 22)
            walkTo(seat, 18), walks++;
        else
            tick();
        if (frame - quietSince > 40 * kSecond) {  // someone of the last wave is left in a corner
            givenUp_.clear();
            map(level).seen = SeenMap(map(level).grid);
            explore([&] { return hostileWithin(45) || gone(); });
            quietSince = frame;
        }
    }
    say("quest", "Baal has left his throne after %d waves", waves);
}

bool Bot::actFive(const std::string& quest) {
    const auto completed = [&](int id) { return [this, id] { return questState(id, kStateCompleted); }; };
    if (quest == "shenk") {
        goTo(kBloodyFoothills);
        clearLevel([&] { return questGoal(kQuestShenk); });
        needGoal(kQuestShenk);
        goHome();
        talk(kLarzuk, 20090);
    } else if (quest == "barbarians") {
        if (!questGoal(kQuestBarbarians)) {
            talk(kQualKehk, 20096);
            goTo(kFrigidHighlands);
            breakPrisons();
            needGoal(kQuestBarbarians);
        }
        goHome();
        talk(kQualKehk, 20110, completed(kQuestBarbarians));
    } else if (quest == "anya") {
        if (!questGoal(kQuestAnya)) {
            if (!has("ice")) {
                talk(kMalah, 20116);
                goTo(kFrozenRiver);
                bot_interact(BOT_UNIT_OBJECT, reachObject(kObjFrozenAnya).id);
                wait(2 * kSecond);
                goHome();
                talk(kMalah, 20127, [&] { return has("ice"); });
            }
            goTo(kFrozenRiver);
            useObject(kObjFrozenAnya, [&] { return !has("ice"); });
            wait(3 * kSecond);
            goHome();
        }
        talk(kMalah, 20132);
        useItem("tr2");
        talk(kAnyaInTown, 20136, completed(kQuestAnya));
    } else if (quest == "nihlathak") {
        if (!hasWaypoint(kHallsOfPain)) talk(kAnyaInTown, 20137, [&] { return findObject(kObjPermanentPortal, nullptr); });
        goTo(kHallsOfVaught);
        kill(kNihlathak);
        needGoal(kQuestNihlathak);
        goHome();
        talk(kAnyaInTown, 20148);
    } else if (quest == "ancients") {
        goTo(kArreatSummit);
        townTrip("before the Ancients");
        busyInTown_ = true;  // leaving the summit during the fight would start it over
        const BotObject altar = reachObject(kObjAncientsAltar);
        BotMonster ancient;
        const auto awake = [&] {
            return !hostiles.empty() && (findMonster(kTalic, &ancient) || findMonster(kMadawc, &ancient) || findMonster(kKorlic, &ancient));
        };
        for (int i = 0; i < 5 && !awake(); i++) {
            bot_interact(BOT_UNIT_OBJECT, altar.id);
            wait(10);
            bot_npc_dialog(altar.id, 20002);
            until(awake, 5 * kSecond);
        }
        for (const int who : {kTalic, kMadawc, kKorlic}) kill(who);
        busyInTown_ = false;
        needGoal(kQuestAncients);
        takeWaypointOf(kWorldstoneKeep2);
    } else if (quest == "baal") {
        goTo(kThroneOfDestruction);
        surviveThrone();
        // The longest fight of the game costs a scroll every few seconds: not with the few that the waves left.
        if (const auto scrolls = [&] { return count(BIK_TP_TOME) + count(BIK_TP_SCROLL); }; scrolls() < 12) {
            goHome();
            townChores();
            if (scrolls() < 12) earnForBoss();
            deadline_ = std::max(deadline_, frame + 40 * 60 * kSecond);
            goTo(kThroneOfDestruction);
        }
        deadline_ = std::max(deadline_, frame + 40 * 60 * kSecond);
        takePortal(kObjWorldstonePortal, kWorldstoneChamber);
        kill(kBaal);
        needGoal(kQuestBaal);
    } else
        return false;
    return true;
}
