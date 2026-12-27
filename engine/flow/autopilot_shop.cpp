// Autopilot: trading. "buy" walks up to a merchant, sells the loot, buys something better to wear and healing potions
// (docs/durchspielen.md). What is worth buying and selling decides autopilot_items.cpp.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "flow/autopilot.h"
#include "flow/autopilot_gear.h"
#include "flow/autopilot_items.h"
#include "flow/autopilot_sight.h"
#include "flow/autopilot_text.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::flow {
namespace {

constexpr int kHz = 60;
constexpr int kPotionReserve = 12;  // gold for at least so many potions stays when he buys something to wear
constexpr int kLongWay = 100;       // whoever wants so many potions has a long way without a merchant ...
constexpr int kLongReserve = 50;    // ... and keeps gold for so many
constexpr int kSpeakReach = 4;      // cells to the merchant from where he speaks to him
constexpr int kSpeakTries = 24;     // clicks on him without an answer, then he goes on without
constexpr int kThrowTries = 24;     // clicks to throw one thing away, then he keeps it
constexpr int kShopVisits = 30;     // how often he opens a shop for fresh potions

bool two_shops(const RouteStep& s) {
    return s.args.size() > 4;
}

// Above the open backpack and left of the sheet a click reaches the world. Thrown things only land where nothing lies
// under the pointer: another place for each try.
bool free_ground(AutopilotView& v, int first, float& x, float& y) {
    constexpr int kAcross = 6, kDown = 4;
    for (int i = 0; i < kAcross * kDown; ++i) {
        const int n = (first + i) % (kAcross * kDown), row = n / kAcross;
        x = float(v.width()) * (0.15f + 0.07f * float(n % kAcross));
        y = float(v.height()) * (0.12f + 0.08f * float(row));
        const AutopilotPick k = v.pick(x, y);
        if (!k.creature && !k.object && !k.enemy) return true;
    }
    return false;
}

}  // namespace

// The merchant nearest to the place (else to himself): walks up and speaks to him. With two places in turn.
Autopilot::Step Autopilot::open_shop(AutopilotView& v, const RouteStep& s) {
    game::GameSession& session = *v.session();
    const game::Hero& h = session.game().hero();
    const size_t place = two_shops(s) && st_.visits % 2 ? 3 : 1;
    const int x = s.args.size() > 2 ? number(s, place) : h.cell_x();
    const int y = s.args.size() > 2 ? number(s, place + 1) : h.cell_y();
    const game::Creature* trader = nullptr;
    for (const game::Creature& c : session.population().creatures())
        // With a place given he may still be on other stairs on his way there.
        if (!c.gone && (c.floor == h.floor || s.args.size() > 2) && v.interaction()->is_trader(c) &&
            (s.args.size() <= 2 || cells(c.cell_x(), c.cell_y(), x, y) <= 40) &&  // not across the map
            (!trader || cells(c.cell_x(), c.cell_y(), x, y) < cells(trader->cell_x(), trader->cell_y(), x, y)))
            trader = &c;
    if (!trader || st_.spoken > kSpeakTries) {
        fail(trader ? "der Händler antwortet nicht auf Klicks" : "kein Händler in der Nähe");
        return Step::Failed;
    }
    // The way there is planned as for "march", which opens the doors; without an answer he comes closer each time (a
    // wall or a bystander is between them). Where that fails he walks blindly.
    if (st_.blind_visit != st_.visits) {
        RouteStep way;
        way.verb = "march";
        for (const int n :
             {trader->cell_x(), trader->cell_y(), (std::max)(1, kSpeakReach - st_.spoken / 3), trader->floor})
            way.args.push_back(std::to_string(n));
        const Step there = step_march(v, way);
        if (there == Step::Busy) return Step::Busy;
        if (there == Step::Failed) st_.blind_visit = st_.visits;
        error_.clear();
    }
    if (walk_up_to(v, *trader)) {
        ++st_.spoken;
        click_creature(v, trader->id);
    }
    return Step::Busy;
}

// Sells one item after the other like a player: pick it up in the backpack, click the merchant's grid, answer yes.
// false when nothing is left to sell.
bool Autopilot::step_sell(AutopilotView& v, const game::HeroCharacter& hero, const rules::ShopStock& stock) {
    const game::HeroInventory& inv = hero.inventory();
    float x = 0, y = 0;
    if (inv.held()) {
        st_.item = inv.held();
        // Every second click answers the question that the first one opened.
        const bool ask = st_.attempts[st_.item]++ % 2 == 0;
        if (st_.attempts[st_.item] <= 8 && v.target(ask ? "hud:shop:0:0" : "hud:yes", x, y)) click_at(x, y);
        cooldown_ = 6;
        return true;
    }
    if (st_.item) {
        if (!inv.item(st_.item)) ++st_.sold, ++sold_;
        st_.item = 0;
    }
    const uint32_t id =
        goods_to_sell(hero, st_.closing && room_for_other_potion(stock) ? Sell::GoodsAndPotions : Sell::Goods);
    const rules::GridItem* g = id ? inv.backpack().find(id) : nullptr;
    if (!g || st_.attempts[id] || !v.target(format("hud:cell:%d:%d", g->x, g->y), x, y)) return false;
    click_at(x, y);
    cooldown_ = 6;
    return true;
}

// "buy <n> [cx cy [cx cy]]": healing potions from the merchant until n are in the backpack or gold, room or stock run
// out. A merchant only fills up his shelf, one he has not just been to lays out a new one: two in turn never run dry.
// Without an open trade window he first speaks to one; he buys with the tab and a right click on the ware. He sells his
// loot first, otherwise the gold only pays for a few potions, and comes back for fresh ones when the shelf is empty.
Autopilot::Step Autopilot::step_buy(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || !session->has_character() || v.state() != State::Playing) return Step::Busy;
    if (st_.phase == 4) return throw_away(v, session->character());  // backpack and trade are shut
    if (st_.phase == 5) st_.phase = 0;                               // closed to visit him again
    if (!in->trade().creature) {
        if (open_shop(v, s) != Step::Failed) return Step::Busy;
        say("Einkauf fällt aus: " + error_);  // like a player he goes on without
        error_.clear();
        return Step::Done;
    }
    errands_done_.insert(in->trade().creature);
    if (const game::Creature* c = creature_by_id(*session, in->trade().creature))
        shops_[c->id] = {c->cell_x(), c->cell_y(), c->floor};
    const game::HeroCharacter& hero = session->character();
    const int have = healing_potions(hero.inventory());
    if (st_.phase == 3) {  // Rechtsklick gemacht: auf den Trank im Rucksack warten
        if (hero.inventory().items().size() <= size_t(st_.serial))
            return ++st_.quiet < 5 * kHz || come_again() ? Step::Busy : Step::Failed;
        const int more = have - st_.had;
        st_.target += uint32_t(more), bought_ += more, st_.phase = 0;
    }
    if (st_.phase == 0 && step_sell(v, hero, in->trade().stock)) return Step::Busy;
    const ShopSpot spot = next_purchase(hero, in->trade().stock, s);
    if (st_.phase == 5 || (!spot.at && !st_.closing)) {  // leaves to come back, or sells the other potions at last
        st_.closing = st_.phase != 5;
        return Step::Busy;
    }
    if (!spot.at) return leave_shop(v, hero);
    const bool page = st_.phase == 0;  // first the tab, then the ware on it
    float x = 0, y = 0;
    if (!v.target(page ? format("hud:shoptab:%d", spot.page) : format("hud:shop:%d:%d", spot.at->x, spot.at->y), x, y))
        return Step::Busy;
    if (page) {
        click_at(x, y);
        st_.phase = 1;
        return Step::Busy;
    }
    st_.serial = uint32_t(hero.inventory().items().size());
    st_.had = have;
    st_.quiet = 0;
    right_click_at(x, y);
    st_.phase = 3;
    return Step::Busy;
}

// The other potions he bought off the shelf and did not sell: he throws them into the world, one after the other.
Autopilot::Step Autopilot::throw_away(AutopilotView& v, const game::HeroCharacter& hero) {
    const game::HeroInventory& inv = hero.inventory();
    float x = 0, y = 0;
    if (inv.held() && st_.quiet++ < kThrowTries) {
        if (free_ground(v, st_.quiet, x, y)) click_at(x, y);
        cooldown_ = 6;
        return Step::Busy;
    }
    const bool stuck = inv.held() != 0;  // shutting the backpack puts it back
    if (!stuck) st_.quiet = 0;
    const uint32_t id = stuck ? 0 : other_potion_carried(inv);
    const rules::GridItem* g = id && st_.attempts[id]++ < 6 ? inv.backpack().find(id) : nullptr;
    if (!g) {
        if (!v.inventory_open()) return Step::Done;
        key("i");
        cooldown_ = 30;
        return Step::Busy;
    }
    if (!v.inventory_open()) {
        key("i");
        cooldown_ = 30;
    } else if (v.target(format("hud:cell:%d:%d", g->x, g->y), x, y)) {
        click_at(x, y);
        cooldown_ = 6;
    }
    return Step::Busy;
}

ShopSpot Autopilot::next_purchase(const game::HeroCharacter& hero, const rules::ShopStock& stock, const RouteStep& s) {
    const int have = healing_potions(hero.inventory());
    const int missing = (std::min)(number(s, 0) - have, hero.inventory().backpack().free_cells() - kSpareRoom);
    ShopSpot spot = potion_for_sale(hero, stock);
    if (spot.at) potion_price_ = spot.price;
    if (!st_.closing) {  // something better to wear first
        const int target = number(s, 0);
        const int want = (std::max)(0, (target >= kLongWay ? kLongReserve : kPotionReserve) - have);
        const GearOffer gear = gear_for_sale(hero, stock, uint32_t(want) * potion_price_);
        const double funds = double(have) * potion_price_ + hero.inventory().gold();
        if (gear.at && beats_potions(gear, funds, double(target) * potion_price_)) {
            if (st_.phase == 0) say(format("buys gear: price %u, %.2f times as strong", gear.price, gear.gain));
            return ShopSpot{gear.page, gear.at, gear.price, false};
        }
    }
    if (missing <= 0) return ShopSpot();
    if (spot.at || spot.too_dear || st_.closing) return spot;
    if (!two_shops(s)) spot = potion_in_the_way(hero, stock);
    if (!spot.at) come_again();
    return spot;
}

Autopilot::Step Autopilot::leave_shop(AutopilotView& v, const game::HeroCharacter& hero) {
    if (!st_.sorted) {
        float x = 0, y = 0;
        if (v.target("hud:sort", x, y)) click_at(x, y);
        st_.sorted = true;
        cooldown_ = 20;
        return Step::Busy;
    }
    say(format("Beute verkauft: %d, Heiltränke gekauft: %u, im Rucksack %d, Gold übrig: %u", st_.sold, st_.target,
               healing_potions(hero.inventory()), hero.inventory().gold()));
    key("i");  // Handel zu, sonst deckt der Rucksack die Welt zu
    cooldown_ = 30;
    st_.phase = 4;
    st_.quiet = 0;
    return Step::Busy;
}

bool Autopilot::come_again() {
    if (++st_.visits >= kShopVisits) return false;
    key("i");
    cooldown_ = 30;
    st_.phase = 5, st_.spoken = 0;
    return true;
}

}  // namespace sacred::flow
