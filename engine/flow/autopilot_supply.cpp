// Autopilot: where he gets healing potions between the purchases of the route (docs/durchspielen.md): the detour to a
// merchant beside the road, and out of potions the way back to the last merchant he knows.
#include <climits>
#include <string>

#include "flow/autopilot.h"
#include "flow/autopilot_items.h"
#include "flow/autopilot_march.h"
#include "flow/autopilot_sight.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::flow {
namespace {

constexpr int kHz = 60;
constexpr int kErrandReach = 40;       // so near a merchant has to be for a detour (cells)
constexpr int kErrandStock = 15;       // fewer healing potions than this and the detour is worth it
constexpr int kErrandBuy = 40;         // potions he wants to carry after the detour
constexpr uint32_t kErrandGold = 900;  // about two of the smallest potions
constexpr int kErrandSeconds = 90;     // longer than this and he gives up on that merchant
constexpr int kSupplyReach = 1500;     // so far he goes back for potions (cells of the way)
constexpr int kSupplyBelow = 15;       // with fewer healing potions than this he goes, some are for the way
constexpr int kSupplyOut = 2;          // with fewer than this he is out of them
constexpr int kSupplyLeast = 4;        // out of them: so many he has to be able to pay, one more per hundred cells
constexpr int kSupplyWorth = 20;       // with some left the way has to bring this many
constexpr int kSupplyBuy = 80;         // potions he wants to carry after it: he fights his way back as well
constexpr int kSupplyRuns = 6;         // at most so many in one section of the route
constexpr int kSupplyPause = 60;       // seconds until he thinks about it again
constexpr int kSecondsPerCell = 3;     // for the way with its fights and rests, then he turns back

}  // namespace

uint32_t Autopilot::errand_trader(AutopilotView& v) const {
    game::GameSession& session = *v.session();
    const game::Hero& h = session.game().hero();
    uint32_t best = 0;
    int best_d = kErrandReach + 1;
    for (const game::Creature& c : session.population().creatures()) {
        if (c.gone || c.floor != h.floor || errands_done_.count(c.id) || !v.interaction()->is_trader(c)) continue;
        const int d = cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y());
        if (d < best_d) best_d = d, best = c.id;
    }
    if (!best) return 0;
    const game::Creature* c = creature_by_id(session, best);
    game::PathOptions opt;
    opt.window = 255;
    opt.far_limit = 127;
    const game::Path p = game::find_path(session.terrain(), h.cell(), game::CellPos{c->cell_x(), c->cell_y(), -1}, opt);
    const bool near_enough = !p.cells.empty() && int(p.cells.size()) <= 2 * kErrandReach &&
                             cells(p.cells.back().x, p.cells.back().y, c->cell_x(), c->cell_y()) <= 4;
    return near_enough ? best : 0;
}

void Autopilot::start_errand(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!errand_.verb.empty() || (s.verb != "walk" && s.verb != "march") || frames_ % kHz != 0 || !session ||
        !v.interaction() || !session->has_combat() || !session->has_character() || v.state() != State::Playing)
        return;
    const game::HeroCharacter& hero = session->character();
    if (healing_potions(hero.inventory()) >= kErrandStock || session->combat().hero_dead() || training_ ||
        v.inventory_open() || v.interaction()->window_open() || attacker(*session, 8) ||
        hero.inventory().gold() + goods_value(hero) < kErrandGold)
        return;
    const uint32_t trader = errand_trader(v);
    if (!trader) return start_supply_run(v);
    const game::Creature* c = creature_by_id(*session, trader);
    errands_done_.insert(trader);
    errand_.verb = "buy";
    errand_.args = {std::to_string(kErrandBuy), std::to_string(c->cell_x()), std::to_string(c->cell_y())};
    errand_since_ = frames_;
    errand_limit_ = uint64_t(kErrandSeconds) * kHz;
    st_ = StepState();
    say("Umweg zum Händler bei " + errand_.args[1] + "," + errand_.args[2]);
}

void Autopilot::end_errand(AutopilotView& v, Step result) {
    const uint64_t spent = frames_ - errand_since_;
    section_limit_ += int(spent);  // the detour does not count against the limit of the section
    if (result == Step::Failed) say("Umweg zum Händler aufgegeben: " + (error_.empty() ? "zu lange" : error_));
    if (!supply_.empty()) {  // whatever went wrong, he goes back to where he left the route
        if (v.inventory_open()) key("i");
        error_.clear();
        errand_ = result == Step::Done ? supply_.front() : supply_.back();
        if (result == Step::Done)
            supply_.pop_front();
        else
            supply_.clear();
        errand_since_ = frames_;
        st_ = StepState();
        return;
    }
    if (v.inventory_open()) key("i");
    error_.clear();
    errand_ = RouteStep();
    st_ = StepState();  // the route plans its way again from here
}

void Autopilot::start_supply_run(AutopilotView& v) {
    game::GameSession& session = *v.session();
    const game::HeroInventory& inv = session.character().inventory();
    const int have = healing_potions(inv);
    if (!protect_ || shops_.empty() || have >= kSupplyBelow || frames_ < supply_next_ ||
        supply_runs_here_ >= kSupplyRuns)
        return;
    supply_next_ = frames_ + uint64_t(kSupplyPause) * kHz;
    const game::Hero& h = session.game().hero();
    game::CellPos shop;
    int near = INT_MAX;
    for (const auto& known : shops_) {
        const int d = cells(known.second.x, known.second.y, h.cell_x(), h.cell_y());
        if (d < near) near = d, shop = known.second;
    }
    if (near > kSupplyReach) return;
    const MarchPlan plan = plan_march(session.vfs(), nullptr, h.cell(), shop.x, shop.y, 4, {});
    const uint32_t price = (std::max)(potion_price_, 1u);
    const uint32_t affordable = (inv.gold() + goods_value(session.character())) / price;
    if (!plan.reached || plan.cells.size() > size_t(kSupplyReach) ||
        affordable < uint32_t(have < kSupplyOut ? kSupplyLeast : kSupplyWorth) + plan.cells.size() / 100)
        return;
    const std::string x = std::to_string(shop.x), y = std::to_string(shop.y);
    errand_.verb = "march";
    errand_.args = {x, y, "5"};
    RouteStep buy, back;
    buy.verb = "buy";
    buy.args = {std::to_string(kSupplyBuy), x, y};
    back.verb = "march";
    back.args = {std::to_string(h.cell_x()), std::to_string(h.cell_y()), "3"};
    supply_ = {buy, back};
    errand_since_ = frames_;
    errand_limit_ = (uint64_t(kErrandSeconds) + kSecondsPerCell * plan.cells.size()) * kHz;
    say("supply run: " + std::to_string(plan.cells.size()) + " cells to the merchant at " + x + "," + y + ", gold " +
        std::to_string(inv.gold()));
    st_ = StepState();
    ++supply_runs_;
    ++supply_runs_here_;
}

}  // namespace sacred::flow
