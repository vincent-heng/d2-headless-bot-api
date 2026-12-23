// Town: the vendors, the gear, the potions, and the way there and back.
//
// Everything the server is asked for is checked in what it shows afterwards: a purchase by the gold, a move by where the item
// is, a sale by the item being gone. The packets themselves have no answer, and a refused one is silent.
#include <algorithm>
#include <cstring>

#include "bot.h"

namespace {
enum Body { NECK = 2, HAND = 4, OFF_HAND = 5, RING = 6, RING2 = 7 };
enum Menu { TRADE = 1, HIRE = 3 };
const int kScrolls = 5;  // town portals to carry
const int kTalkRange = 4;
const int kTripPause = 120 * kSecond;  // between two town trips: one that could not help must not repeat at once

struct Vendors {
    int healer, potions, smith, mercenaries, cain;
};
Vendors vendorsOf(int act) {
    switch (act) {
        case 1: return {kAkara, kAkara, kCharsi, kKashya, kCainAct1};
        case 2: return {kFara, kDrognan, kFara, kGreiz, kCainAct2};
        case 3: return {kOrmus, kOrmus, kHratli, kAsheara, kCainAct3};
        case 4: return {kJamella, kJamella, kHalbu, kTyraelAct4, kCainAct4};
        default: return {kMalah, kMalah, kLarzuk, kQualKehk, kCainAct5};
    }
}
bool hasLootToSell(const std::vector<BotItem>& held) {
    return std::any_of(held.begin(), held.end(), [](const BotItem& i) {
        return i.loc == BIL_INVENTORY && i.page == 0 && i.sellValue > 0 && i.kind == BIK_OTHER && !isQuestItem(i.code);
    });
}
}  // namespace

std::vector<BotItem> Bot::items() {
    std::vector<BotItem> v(160);
    v.resize((size_t)std::max(0, bot_items(game, name, v.data(), (int)v.size())));
    return v;
}

int Bot::count(int kind) {
    int n = 0;
    for (const BotItem& i : items())
        if (i.kind == kind && (i.loc == BIL_BELT || (i.loc == BIL_INVENTORY && i.page == 0)))
            n += kind == BIK_TP_TOME || kind == BIK_ID_TOME ? i.qty : 1;
    return n;
}

bool Bot::hasFreePortal() { return count(BIK_TP_SCROLL) + count(BIK_TP_TOME) > 0; }

// ---- Potions ------------------------------------------------------------------------------------------------------------

bool Bot::drinkFromBelt(int kind, int alternative) {
    const std::vector<BotItem> held = items();
    for (const int wanted : {kind, alternative}) {
        const BotItem *best = nullptr, *spare = nullptr;
        for (const BotItem& i : held) {
            if (i.kind != wanted) continue;
            if (i.loc == BIL_BELT && (!best || i.tier > best->tier)) best = &i;
            if (i.loc == BIL_INVENTORY && i.page == 0) spare = &i;
        }
        if (!best) continue;
        bot_use_potion(best->id);
        if (spare) bot_item_to_belt_auto(spare->id);  // into the slot that is free now
        return true;
    }
    return false;
}

void Bot::refillBelt() {
    for (const int kind : {BIK_REJUV, BIK_HEALTH, BIK_MANA}) {
        for (bool moved = true; moved;) {
            moved = false;
            for (const BotItem& i : items()) {
                if (i.kind != kind || i.loc != BIL_INVENTORY || i.page != 0) continue;
                const uint32_t id = i.id;
                bot_item_to_belt_auto(id);
                moved = until(
                    [&] {
                        for (const BotItem& x : items())
                            if (x.id == id) return x.loc == BIL_BELT;
                        return true;
                    },
                    10);
                break;  // the belt has no room for this kind when it did not move
            }
        }
    }
}

// ---- The cursor -----------------------------------------------------------------------------------------------------------

void Bot::moveToCursor(uint32_t id) {
    for (const BotItem& i : items())
        if (i.id == id)
            i.loc == BIL_EQUIPPED ? bot_unequip(i.bodyLoc) : i.loc == BIL_BELT ? bot_belt_to_cursor(id) : bot_item_to_cursor(id);
    const bool held = until(
        [&] {
            for (const BotItem& i : items())
                if (i.id == id) return i.loc == BIL_CURSOR;
            return false;
        },
        kSecond);
    if (!held) throw Failed{"an item could not be taken to the cursor"};
}

bool Bot::putInBackpack(uint32_t id) {
    const std::vector<BotItem> held = items();
    const auto it = std::find_if(held.begin(), held.end(), [&](const BotItem& i) { return i.id == id; });
    int x = 0, y = 0;
    if (it == held.end() || !backpackSpot(held, it->w, it->h, &x, &y)) return false;
    bot_item_to_grid(id, x, y, 0);
    return until(
        [&] {
            for (const BotItem& i : items())
                if (i.id == id) return i.loc == BIL_INVENTORY;
            return false;
        },
        kSecond);
}

// Drops the least valuable loot until a w x h item fits.
void Bot::makeRoom(int w, int h) {
    emptyCursor();
    for (int guard = 0; guard < 20; guard++) {
        const std::vector<BotItem> held = items();
        if (backpackSpot(held, w, h, nullptr, nullptr)) return;
        const auto spare = [](const BotItem& i) {
            const bool potion = i.kind == BIK_HEALTH || i.kind == BIK_MANA || i.kind == BIK_REJUV;
            return i.loc == BIL_INVENTORY && i.page == 0 && (potion || i.kind == BIK_OTHER || i.slot) && !isQuestItem(i.code);
        };
        const BotItem* least = nullptr;
        for (const BotItem& i : held)
            if (spare(i) && (!least || i.sellValue / std::max(1, i.w * i.h) < least->sellValue / std::max(1, least->w * least->h))) least = &i;
        if (!least) return tidyBackpack(w, h);
        say("gear", "dropping %s to make room", least->name[0] ? least->name : least->code);
        const uint32_t id = least->id;
        refusedLoot_.insert(id);
        moveToCursor(id);
        bot_drop_cursor_item(id);
        wait(10);
    }
}

// Quest items lie where they were dropped into the bag, with holes too small between them: moves them to the left until a
// w x h item fits.
void Bot::tidyBackpack(int w, int h) {
    say("gear", "tidying the backpack");
    for (int pass = 0; pass < 3; pass++) {
        std::vector<BotItem> order = items();
        order.erase(std::remove_if(order.begin(), order.end(), [](const BotItem& i) { return i.loc != BIL_INVENTORY || i.page != 0; }), order.end());
        std::sort(order.begin(), order.end(), [](const BotItem& a, const BotItem& b) { return a.w * a.h > b.w * b.h; });
        for (const BotItem& i : order) {
            if (backpackSpot(items(), w, h, nullptr, nullptr)) return;
            std::vector<BotItem> others = items();
            others.erase(std::remove_if(others.begin(), others.end(), [&](const BotItem& x) { return x.id == i.id; }), others.end());
            int x = 0, y = 0;
            if (!backpackSpot(others, i.w, i.h, &x, &y) || x * 4 + y >= i.x * 4 + i.y) continue;
            moveToCursor(i.id);
            emptyCursor();  // into the first free cells
        }
    }
}

// An item left on the cursor blocks portals, trades and attacks.
void Bot::emptyCursor() {
    for (const BotItem& i : items()) {
        if (i.loc != BIL_CURSOR || putInBackpack(i.id)) continue;
        if (isQuestItem(i.code)) {  // down for a moment: room can only be made with an empty hand
            bot_drop_cursor_item(i.id);
            wait(10);
            pickUp(i.code);
            return;
        }
        say("gear", "no room for %s: dropped", i.name);
        bot_drop_cursor_item(i.id);
        wait(10);
    }
}

// ---- Vendors ---------------------------------------------------------------------------------------------------------------

BotMonster Bot::openNpc(int npc, int menu) {
    const long long open = bot_interacted_npc(game, name);
    if (open > 0) closeNpc((uint32_t)open);
    const BotMonster m = reachMonster(npc, kTalkRange);
    for (int i = 0; i < 4; i++) {
        if (i) reachMonster(npc, i % 2 ? 2 : kTalkRange);  // they stroll about
        bot_interact(BOT_UNIT_MONSTER, m.id);
        until([&] { return bot_interacted_npc(game, name) == (long long)m.id; }, i ? 2 * kSecond : 6);  // the server walks up to them
        wait(2);
        bot_npc_open(m.id);
        wait(6);
        if (menu) bot_npc_menu(m.id, menu, 0);
        wait(8);
        if (bot_interacted_npc(game, name) == (long long)m.id) return m;
        closeNpc(m.id);
    }
    const BotMonster now = reachMonster(npc, kTalkRange);
    say("town", "NPC %d at (%d,%d) does not answer, standing at (%d,%d)", npc, now.x, now.y, me.x, me.y);
    throw Failed{"NPC " + std::to_string(npc) + " does not answer"};
}

void Bot::closeNpc(uint32_t npc) {
    bot_npc_close(npc);
    wait(8);
}

void Bot::buySupplies() {
    const BotMonster npc = openNpc(vendorsOf(act()).potions, TRADE);
    std::vector<BotStoreItem> store(256);
    const auto readStore = [&] {
        store.resize(256);
        store.resize((size_t)std::max(0, bot_store_items(game, name, npc.id, store.data(), 256)));
        return !store.empty();
    };
    if (!until(readStore, 2 * kSecond)) say("town", "the store of NPC %d is empty", npc.type);
    // The best one that leaves enough gold for the others.
    const auto buy = [&](int kind, int share) {
        readStore();
        bot_stats(game, name, &stats);
        const BotStoreItem* best = nullptr;
        for (const BotStoreItem& s : store)
            if (s.kind == kind && s.price > 0 && s.price * share <= stats.gold && (!best || s.tier > best->tier)) best = &s;
        const std::vector<BotItem> held = items();
        // A scroll goes into the tome, which takes 20 and no other place.
        const bool inTome = kind == BIK_TP_SCROLL && std::any_of(held.begin(), held.end(), [](const BotItem& i) {
            return i.kind == BIK_TP_TOME && i.loc == BIL_INVENTORY && i.page == 0 && i.qty < 20;
        });
        if (!best || (!inTome && !backpackSpot(held, 1, kind == BIK_TP_TOME ? 2 : 1, nullptr, nullptr))) return false;
        const int gold = stats.gold;
        bot_buy_item(npc.id, best->id, 0, 0, best->price);
        return until([&] { return bot_stats(game, name, &stats) && stats.gold < gold; }, 15);
    };
    makeRoomAtVendor(npc.id);
    const int gold = stats.gold, health = me.level < 8 ? 5 : me.level < 20 ? 8 : 12;
    if (!hasFreePortal()) buy(BIK_TP_SCROLL, 1);
    const std::vector<BotItem> held = items();
    if (std::none_of(held.begin(), held.end(), [](const BotItem& i) { return i.kind == BIK_TP_TOME; })) buy(BIK_TP_TOME, 3);
    // Without mana a caster has no weapon: some of everything first, then the rest of the health potions.
    if (build_.caster && me.level >= 8) {
        while (count(BIK_HEALTH) < 4 && buy(BIK_HEALTH, 2)) {}
        while (count(BIK_TP_TOME) + count(BIK_TP_SCROLL) < 6 && buy(BIK_TP_SCROLL, 2)) {}
        while (count(BIK_MANA) < build_.manaPotions && buy(BIK_MANA, 2)) {}
    }
    while (count(BIK_HEALTH) < health && buy(BIK_HEALTH, 2)) {}
    while (count(BIK_TP_TOME) + count(BIK_TP_SCROLL) < (stats.gold > 2000 ? 18 : kScrolls) && buy(BIK_TP_SCROLL, 3)) {}
    while (count(BIK_MANA) < build_.manaPotions && buy(BIK_MANA, 3)) {}
    closeNpc(npc.id);
    refillBelt();
    say("town", "%d gold spent, %d left; %d health and %d mana potions, %d town portals", gold - stats.gold, stats.gold, count(BIK_HEALTH),
        count(BIK_MANA), count(BIK_TP_TOME) + count(BIK_TP_SCROLL));
}

// Potions picked up on the way fill the bag until no scroll fits: sells the identify scrolls (Cain does it for free) and the
// weakest potions, until there is room for a tome.
void Bot::makeRoomAtVendor(uint32_t npc) {
    const bool cainFree = questState(kQuestCain, kStateCompleted);
    for (int guard = 0; guard < 16; guard++) {
        const std::vector<BotItem> held = items();
        const bool room = backpackSpot(held, 1, 2, nullptr, nullptr);
        const BotItem* worst = nullptr;
        for (const BotItem& i : held) {
            if (i.loc != BIL_INVENTORY || i.page != 0) continue;
            const bool scroll = i.kind == BIK_ID_SCROLL && cainFree;
            const bool potion = !room && (i.kind == BIK_MANA ? count(BIK_MANA) > build_.manaPotions / 2 : i.kind == BIK_HEALTH && count(BIK_HEALTH) > 6);
            if (scroll) { worst = &i; break; }
            if (potion && (!worst || std::string(i.code + 2) < std::string(worst->code + 2))) worst = &i;  // hp1 ... hp5
        }
        if (!worst) return;
        const uint32_t id = worst->id;
        bot_sell_item(npc, id, 0);
        if (!until([&] {
                const std::vector<BotItem> now = items();
                return std::none_of(now.begin(), now.end(), [&](const BotItem& x) { return x.id == id && x.loc == BIL_INVENTORY; });
            }, 15)) return;
    }
}

void Bot::sellAndRepair() {
    const BotMonster npc = openNpc(vendorsOf(act()).smith, TRADE);
    int sold = 0;
    for (const BotItem& i : items()) {
        if (i.loc != BIL_INVENTORY || i.page != 0 || i.sellValue <= 0 || i.kind != BIK_OTHER || isQuestItem(i.code)) continue;
        bot_sell_item(npc.id, i.id, 0);
        const uint32_t id = i.id;
        sold += until(
            [&] {
                const std::vector<BotItem> now = items();
                return std::none_of(now.begin(), now.end(), [&](const BotItem& x) { return x.id == id && x.loc == BIL_INVENTORY; });
            },
            15);
    }
    bot_stats(game, name, &stats);
    if (stats.repairCost > 0 && stats.repairCost <= stats.gold) {
        bot_repair(npc.id, 0, 1);
        until([&] { return bot_stats(game, name, &stats) && stats.repairCost == 0; }, kSecond);
    } else if (stats.repairCost > 0) {  // not everything then: the weapon first (body location 4), it does nothing once broken
        for (const bool weapon : {true, false})
            for (const BotItem& i : items())
                if (i.loc == BIL_EQUIPPED && (i.slot == 4) == weapon && i.durPct >= 0 && i.durPct < 50) {
                    bot_repair(npc.id, i.id, 0);  // refused when it costs too much
                    wait(6);
                }
        bot_stats(game, name, &stats);
    }
    if (sold) say("town", "%d items sold, %d gold", sold, stats.gold);
    const bool bought = buyGear(npc.id);
    closeNpc(npc.id);
    if (bought) wearBestGear();
}

// What the smith sells and is better than what is worn, once per game: with half of the gold, or all of it for a fighter
// without a weapon.
bool Bot::buyGear(uint32_t smith) {
    if (shopped_) return false;
    shopped_ = true;
    const std::vector<BotItem> worn = items();
    const bool unarmed =
        !build_.caster && std::none_of(worn.begin(), worn.end(), [](const BotItem& i) { return i.loc == BIL_EQUIPPED && i.slot == 4; });
    std::vector<BotStoreItem> store(256);
    store.resize((size_t)std::max(0, bot_store_items(game, name, smith, store.data(), 256)));
    std::set<int> slots;  // one item for each place
    for (int guard = 0; guard < 6; guard++) {
        const BotStoreItem* best = nullptr;
        double gain = 3;
        for (const BotStoreItem& s : store) {
            const int share = unarmed && s.gear.slot == 4 ? 1 : 2;
            if (!s.gear.slot || slots.count(s.gear.slot) || s.price <= 0 || s.price * share > stats.gold) continue;
            const double score = gearScore(build_, s.gear), better = score - wornScore(s.gear, nullptr);
            if (score > 0 && better > gain && backpackSpot(items(), s.gear.w, s.gear.h, nullptr, nullptr)) best = &s, gain = better;
        }
        if (!best) break;
        const int gold = stats.gold;
        bot_buy_item(smith, best->id, 0, 0, best->price);
        const bool ok = until([&] { return bot_stats(game, name, &stats) && stats.gold < gold; }, kSecond);
        say("town", "%s %s for %d gold", ok ? "bought" : "could not buy", best->code, best->price);
        slots.insert(best->gear.slot);
    }
    return !slots.empty();
}

int Bot::reviveDebt() {
    BotMerc merc = {};
    return bot_merc(game, name, &merc) == 1 && merc.has && !merc.alive && mercWorth(merc.reviveCost) ? merc.reviveCost : 0;
}

// One that fell again soon after the last revival will do so once more: that ate half of the gold of a campaign.
bool Bot::mercWorth(int price) {
    return frame - revivedAt_ > 20 * 60 * kSecond || stats.gold + stats.goldBank >= 8 * price;
}

void Bot::hireOrReviveMercenary() {
    BotMerc merc = {};
    const bool has = bot_merc(game, name, &merc) == 1 && merc.has;
    if (has && merc.alive) return;
    // Kashya lends rogues after Blood Raven; the other acts, and an expansion character of level 8, just pay.
    if (!has && me.level < 8 && !questState(kQuestBloodRaven, kStateCompleted)) return;
    const int price = has ? merc.reviveCost : 500;
    if (has && !mercWorth(price)) return;
    // Never with the last gold: a broken weapon or no scroll home costs more than fighting alone for a while.
    const int reserve = has && me.level >= 15 ? 2000 + stats.repairCost : 0;
    if (stats.gold < price && stats.gold + stats.goldBank >= price + reserve) bankGold(true);
    if (stats.gold < price || stats.gold + stats.goldBank < price + reserve) {
        if (has) say("town", "mercenary: dead, %d gold to revive, %d carried and %d stored", price, stats.gold, stats.goldBank);
        return;
    }
    const BotMonster npc = openNpc(vendorsOf(act()).mercenaries, HIRE);
    const int gold = stats.gold;
    if (has)
        bot_revive_merc(npc.id);
    else {
        BotMercOffer offers[32];
        const int n = bot_merc_offers(game, name, npc.id, offers, 32);
        const BotMercOffer* best = nullptr;
        for (int i = 0; i < n; i++)
            if (offers[i].cost * 3 <= gold * 2 && (!best || offers[i].level > best->level)) best = &offers[i];
        if (best) bot_hire_merc(npc.id, best->nameId);
    }
    const bool ok = until([&] { return bot_merc(game, name, &merc) == 1 && merc.alive; }, 2 * kSecond);
    closeNpc(npc.id);
    if (ok) revivedAt_ = frame;
    say("town", "mercenary: %s", ok ? (has ? "revived" : "hired") : "none");
}

// A death costs a share of the gold carried and leaves the rest on the ground: only pocket money stays out of the stash.
void Bot::bankGold(bool shopping) {
    const int kPocket = pocketMoney(), kWithdraw = shopping ? me.level * 10000 - stats.gold : 6000;  // the purse holds 10000 per level
    const bool deposit = !shopping && stats.gold > 2 * kPocket, withdraw = shopping || (stats.gold < kPocket && stats.goldBank > 0);
    if (!deposit && !withdraw) return;
    const uint32_t id = reachObject(kObjStash).id;
    bot_interact(BOT_UNIT_OBJECT, id);
    wait(12);
    const int gold = stats.gold;
    if (deposit)
        bot_click_button(BOT_BUTTON_STASH_DEPOSIT, gold - kPocket);
    else
        bot_click_button(BOT_BUTTON_STASH_WITHDRAW, std::min(stats.goldBank, kWithdraw));
    const bool ok = until([&] { return bot_stats(game, name, &stats) && stats.gold != gold; }, 2 * kSecond);
    bot_click_button(BOT_BUTTON_STASH_CLOSE, 0);
    wait(6);
    say("town", "gold %s the stash: %d carried, %d stored%s", deposit ? "into" : "out of", stats.gold, stats.goldBank, ok ? "" : " (refused)");
}

// ---- Gear --------------------------------------------------------------------------------------------------------------------

void Bot::identifyGear() {
    const auto unknown = [&] {
        const std::vector<BotItem> held = items();
        return std::any_of(held.begin(), held.end(),
                           [](const BotItem& i) { return i.unid && i.slot && i.loc == BIL_INVENTORY && i.page == 0; });
    };
    if (unknown() && questState(kQuestCain, kStateCompleted)) {  // Cain does it for free once he is rescued
        const BotMonster cain = openNpc(vendorsOf(act()).cain, 0);
        bot_identify_all(cain.id);
        until([&] { return !unknown(); }, kSecond);
        closeNpc(cain.id);
    }
    for (const BotItem& i : items()) {
        if (!i.unid || !i.slot || i.loc != BIL_INVENTORY || i.page != 0) continue;
        const std::vector<BotItem> held = items();
        const auto reader = std::find_if(held.begin(), held.end(), [](const BotItem& x) {
            return x.loc == BIL_INVENTORY && (x.kind == BIK_ID_SCROLL || (x.kind == BIK_ID_TOME && x.qty > 0));
        });
        if (reader == held.end()) return;
        const uint32_t target = i.id, scroll = reader->id;
        until(
            [&] {
                for (const BotItem& x : items())
                    if (x.id == target) return !x.unid;
                return true;
            },
            2 * kSecond, [&] { bot_use_item_on_item(target, scroll); }, 12);
    }
}

double Bot::wornScore(const BotItem& candidate, int* bodyLoc) {
    double at[12] = {};
    for (const BotItem& i : items())
        if (i.loc == BIL_EQUIPPED && i.bodyLoc < 12) at[i.bodyLoc] = std::max(1.0, gearScore(build_, i));
    int body = candidate.slot;
    if (body == RING && at[RING2] < at[RING]) body = RING2;
    if (bodyLoc) *bodyLoc = body;
    bool bothHands = false;  // the weapon worn now leaves no hand for a shield
    for (const BotItem& i : items()) bothHands |= i.loc == BIL_EQUIPPED && i.slot == 4 && i.twoHanded;
    return body < 12 ? at[body] + (candidate.twoHanded ? at[OFF_HAND] : 0) + (body == OFF_HAND && bothHands ? at[HAND] : 0) : 1e9;
}

void Bot::wearBestGear() {
    for (int guard = 0; guard < 12; guard++) {
        const std::vector<BotItem> held = items();
        const BotItem* best = nullptr;
        double gain = 1;  // changing for less is not worth it
        for (const BotItem& i : held) {
            if (i.loc != BIL_INVENTORY || i.page != 0 || refusedGear_.count(i.id)) continue;
            const double score = gearScore(build_, i);
            if (score > 0 && score - wornScore(i, nullptr) > gain) best = &i, gain = score - wornScore(i, nullptr);
        }
        if (!best) return;
        int body = 0;
        wornScore(*best, &body);
        const auto worn = [&](int at) {
            const auto it =
                std::find_if(held.begin(), held.end(), [&](const BotItem& i) { return i.loc == BIL_EQUIPPED && i.bodyLoc == at; });
            return it == held.end() ? nullptr : &*it;
        };
        refusedGear_.insert(best->id);  // one try each per game
        // One thing at a time in the hands: what the new item excludes comes off first.
        const int other = body == HAND ? OFF_HAND : body == OFF_HAND ? HAND : 0;
        const BotItem* inOther = other ? worn(other) : nullptr;
        if (inOther && best->twoHanded) {
            moveToCursor(inOther->id);
            emptyCursor();
        } else if (inOther && body == OFF_HAND && inOther->twoHanded)
            continue;
        say("gear", "wearing %s", best->name[0] ? best->name : best->code);
        moveToCursor(best->id);
        worn(body) ? bot_swap_equipped(best->id, body) : bot_equip(best->id, body);
        const bool on = until(
            [&] {
                for (const BotItem& i : items())
                    if (i.id == best->id) return i.loc == BIL_EQUIPPED;
                return false;
            },
            kSecond);
        if (!on) say("gear", "refused by the server");
        emptyCursor();
        levelsAt_ = -1000;
    }
}

void Bot::loot(int radius) {
    static BotGroundItem g[128];
    bool any = false;
    for (int guard = 0; guard < 30 && !hostileWithin(8); guard++) {
        const int n = bot_ground_items(game, name, radius, g, 128);
        const std::vector<BotItem> held = items();
        const BotGroundItem* pick = nullptr;
        for (int i = 0; i < n; i++) {
            const BotGroundItem& x = g[i];
            if (refusedLoot_.count(x.id) || !map(level).grid.at({x.x, x.y})) continue;  // or it lies across the border
            bool want = isQuestItem(x.code) || x.amount > 0;
            if (!want && backpackSpot(held, x.w, x.h, nullptr, nullptr)) {
                if (x.kind == BIK_HEALTH || x.kind == BIK_MANA)
                    want = count(x.kind) < (x.kind == BIK_MANA ? build_.manaPotions + 2 : 10) && x.tier * 8 >= me.level - 8;
                else if (x.kind == BIK_REJUV)
                    want = count(BIK_REJUV) < 8;
                else if (x.kind == BIK_TP_SCROLL)
                    want = count(BIK_TP_SCROLL) + count(BIK_TP_TOME) < kScrolls;
                else if (x.kind == BIK_ID_SCROLL)
                    want = count(BIK_ID_SCROLL) < 3;
                else if (x.kind == BIK_OTHER && x.gear.slot)
                    want =
                        x.quality >= 5 || (x.quality == 4 && (x.w * x.h <= 4 || stats.gold < 5000)) || gearScore(build_, x.gear) > wornScore(x.gear, nullptr) + 1;
            }
            if (want && (!pick || distance(pos(), {x.x, x.y}) < distance(pos(), {pick->x, pick->y}))) pick = &x;
        }
        if (!pick) break;
        const uint32_t id = pick->id;
        refusedLoot_.insert(id);  // one try each
        any = true;
        const std::string what = pick->amount ? std::to_string(pick->amount) + " gold" : pick->name[0] ? pick->name : pick->code;
        const Cell at{pick->x, pick->y};
        if (!walkTo(at, 5, QUIET)) continue;
        const bool taken = until(
            [&] {
                const int k = bot_ground_items(game, name, radius + 20, g, 128);
                return std::none_of(g, g + std::max(k, 0), [&](const BotGroundItem& x) { return x.id == id; });
            },
            3 * kSecond, [&] { bot_pickup_item(id); });
        say("loot", "%s%s", what.c_str(), taken ? "" : ": out of reach");
    }
    if (any) refillBelt();
}

// ---- Town trips ---------------------------------------------------------------------------------------------------------------

void Bot::recoverCorpse() {
    BotCorpse c;
    for (int i = 0; i < 3 && bot_player_corpse(game, name, &c) == 1; i++) {
        say("town", "taking the gear back from the corpse at (%d,%d)", c.x, c.y);
        const uint32_t id = c.id;
        walkTo({c.x, c.y}, 4, QUIET);
        until([&] { return bot_player_corpse(game, name, &c) != 1 || c.id != id; }, 5 * kSecond,
              [&] { bot_interact(BOT_UNIT_PLAYER, id); });
    }
}

// Quest rewards that are drunk or read once: more life, more resistance.
void Bot::drinkQuestPotions() {
    for (const char* code : {"xyz", "tr2", "ass"})
        if (has(code)) useItem(code);
}

void Bot::townChores() {
    if (!inTown()) return;
    busyInTown_ = true;
    // One chore that fails (an NPC out of reach) must not cost the others, or the quest.
    const auto chore = [&](const char* what, const std::function<void()>& work) {
        std::string why;
        try {
            work();
        } catch (const Failed& f) { why = f.why; }
        if (!why.empty()) say("town", "chore skipped (%s): %s", what, why.c_str());
    };
    bot_stats(game, name, &stats);
    chore("cursor", [&] { emptyCursor(); });
    if (!shopped_ && stats.goldBank > 8000)
        chore("stash", [&] { bankGold(true); });  // savings are for the smith's best
    else if (stats.gold < pocketMoney())
        chore("stash", [&] { bankGold(); });
    chore("quest rewards", [&] { drinkQuestPotions(); });
    chore("identify", [&] { identifyGear(); });
    chore("gear", [&] { wearBestGear(); });
    if (me.life < me.maxlife) chore("heal", [&] { closeNpc(openNpc(vendorsOf(act()).healer, 0).id); });
    const std::vector<BotItem> held = items();
    const bool toSell = hasLootToSell(held);
    if (toSell || stats.repairCost > 0 || (!shopped_ && stats.gold > 300)) chore("sell and repair", [&] { sellAndRepair(); });
    chore("supplies", [&] { buySupplies(); });
    chore("mercenary", [&] { hireOrReviveMercenary(); });
    if (stats.gold > 2 * pocketMoney()) chore("stash", [&] { bankGold(); });
    lastTripAt_ = frame;
    busyInTown_ = false;
}

bool Bot::needsTown() {
    if (busyInTown_ || inTown() || frame - lastTripAt_ < kTripPause / 40) return false;
    if (frame - supplyCheckAt_ < (inDanger() ? 4 : kSecond / 3)) return suppliesLow_;
    supplyCheckAt_ = frame;
    const std::vector<BotItem> held = items();
    const bool dry = count(BIK_HEALTH) + count(BIK_REJUV) == 0;
    // The healer asks for nothing. With potions left the retreat starts later: they need a moment to work.
    // The big ones of each act hit harder than that.
    if (me.life * 100 < me.maxlife * ((bossNear() && act() >= 4) || inDangerAt(level) ? 65 : inDanger() ? 55 : dry ? 45 : 28) && hasFreePortal()) return suppliesLow_ = true;
    // At this rate the next two seconds are the last ones: opening the portal takes one of them.
    const int losing = std::max(lifeLost_, lifeBefore_ - me.life);
    if (me.life * 100 < me.maxlife * 65 && me.life < 2 * losing && hasFreePortal()) return suppliesLow_ = true;
    // The last waves take a whole life in four seconds: there the speed counts, not what is left.
    if (inDangerAt(level) && me.life * 100 < me.maxlife * 85 && me.life < 4 * losing && hasFreePortal()) return suppliesLow_ = true;
    // The healer fills up the mana too: a scroll costs less than the potions, and a caster without mana only hits with a staff.
    if (outOfMana() && frame - lastTripAt_ > 10 * kSecond && count(BIK_TP_TOME) + count(BIK_TP_SCROLL) > 3 && hostileWithin(20)) return suppliesLow_ = true;
    if (frame - lastTripAt_ < kTripPause) return suppliesLow_ = false;
    const bool broken = stats.minDurPct <= 5 && stats.repairCost > 0 && stats.repairCost <= stats.gold + stats.goldBank;
    const bool full = !backpackSpot(held, 2, 3, nullptr, nullptr) && hasLootToSell(held);
    return suppliesLow_ = ((dry && stats.gold >= 150) || broken || full) && hasFreePortal();
}

bool Bot::outOfMana() {
    if (!build_.caster || me.level < 12 || count(BIK_MANA) + count(BIK_REJUV) > 0) return false;
    int cheapest = 1000;
    const std::map<int, int> levels = skillLevels();
    for (const Attack& a : build_.attacks)
        if (levels.count(a.skill)) cheapest = std::min(cheapest, a.mana);
    return cheapest < 1000 && stats.mana < cheapest;
}

bool Bot::bossNear() const {
    return std::any_of(hostiles.begin(), hostiles.end(), [](const BotMonster& m) {
        return m.type == kAndariel || m.type == kDuriel || m.type == kMephisto || m.type == kDiablo || m.type == kBaal;
    });
}

bool Bot::inDanger() const {
    return bossNear() || inDangerAt(level);
}

// Opens the way home before it is needed: next to a boss, or in the hardest places, there is no time to read a scroll.
void Bot::readyPortal() {
    if (frame - portalReadyAt_ < 5 * kSecond || inTown() || count(BIK_TP_SCROLL) + count(BIK_TP_TOME) < 2) return;
    portalReadyAt_ = frame;
    BotObject o[64];
    const int n = bot_objects(game, name, 12, o, 64);
    if (std::any_of(o, o + std::max(n, 0), [](const BotObject& x) { return x.classId == kObjTownPortal; })) return;
    for (const BotItem& i : items())
        if (i.loc == BIL_INVENTORY && i.page == 0 && (i.kind == BIK_TP_SCROLL || (i.kind == BIK_TP_TOME && i.qty > 0))) {
            bot_use_item_at(i.id, me.x, me.y);
            wait(12);
            return;
        }
}

bool Bot::openPortalHome() {
    if (inTown()) return true;
    emptyCursor();
    const std::vector<BotItem> held = items();
    const auto usable = [](const BotItem& i) {
        return i.loc == BIL_INVENTORY && i.page == 0 && (i.kind == BIK_TP_SCROLL || (i.kind == BIK_TP_TOME && i.qty > 0));
    };
    const auto scroll = std::find_if(held.begin(), held.end(), usable);
    if (scroll == held.end()) return false;
    BotObject portal = {};
    const auto inView = [&] {
        BotObject o[64];
        const int n = bot_objects(game, name, 12, o, 64);
        bool any = false;
        for (int i = 0; i < n; i++)  // the nearest
            if (o[i].classId == kObjTownPortal && (!any || distance(pos(), {o[i].x, o[i].y}) < distance(pos(), {portal.x, portal.y})))
                portal = o[i], any = true;
        return any;
    };
    // Hit while reading, the scroll does nothing: again, soon.
    if (!until(inView, 4 * kSecond, [&] { if (!inView()) bot_use_item_at(scroll->id, me.x, me.y); }, 15)) {
        say("travel", "no town portal appeared");
        return false;
    }
    int renewAt = frame + kSecond;
    return until([&] { return inTown(); }, 8 * kSecond, [&] {
        // Monsters all around bar the way even to a portal a few steps off: a new one opens right here.
        if (frame >= renewAt && distance(pos(), {portal.x, portal.y}) > 2) {
            bot_use_item_at(scroll->id, me.x, me.y);
            say("travel", "no way to the portal %.0f cells away: another one", distance(pos(), {portal.x, portal.y}));
            renewAt = frame + 2 * kSecond;
            return;
        }
        inView();
        bot_interact(BOT_UNIT_OBJECT, portal.id);
    }, 10);
}

void Bot::townTrip(const char* why) {
    if (inTown() || busyInTown_) return;
    const int from = level;
    lastTripAt_ = frame;
    suppliesLow_ = false;
    say("town", "going to town (%s)", why);
    say("town", "since the last trip: %d skill attacks, %d plain ones, %d kills; mana %d of %d", skillHits_, plainHits_, kills_ - killsAtTrip_,
        stats.mana, stats.maxmana);
    skillHits_ = plainHits_ = 0, killsAtTrip_ = kills_;
    bossWasNear_ = bossNear();
    if (!openPortalHome()) {
        say("town", "no way to town from here, going on");
        return;
    }
    trips_++;
    const bool fromBoss = bossWasNear_;
    const Cell arrival = pos();
    townChores();
    // A death costs gold, going home does not: without a way back out of the next fight this attempt is over.
    const bool halfWay = (fromBoss || inDangerAt(from)) && !homeBelow_;  // what was done there is lost with the game
    const bool poor = count(BIK_HEALTH) == 0 && stats.gold < 300;
    if (halfWay && (poor || !hasFreePortal())) earnForBoss();
    if (!hasFreePortal() && !homeBelow_) throw Failed{kNoPortals};
    // Not right back into the pack that just won: it waits at the portal. The waypoint is a walk away from it.
    const bool again = frame - lastRetreatAt_ < 90 * kSecond && hasWaypoint(from);
    lastRetreatAt_ = frame;
    if (std::string(why) == "in a fight" && (inDangerAt(from) || again) && !fromBoss) return goTo(from);
    walkTo(arrival, 12);  // the portal is near there
    BotObject back;
    try {
        back = reachObject(kObjTownPortal, 4);
    } catch (const Failed& f) {
        say("travel", "%s: back the long way", f.why.c_str());
        return goTo(from);
    }
    if (!until([&] { return level == from; }, 10 * kSecond, [&] { bot_interact(BOT_UNIT_OBJECT, back.id); }))
        throw Failed{"the town portal does not lead back to level " + std::to_string(from)};
}
