#include "flow/autopilot_gates.h"

#include <algorithm>
#include <set>
#include <string>

#include "flow/autopilot_sight.h"
#include "flow/autopilot_text.h"

namespace sacred::flow {
namespace {

constexpr int kTeleport = 30;   // cells: farther from one look to the next is no walk
constexpr int kArrived = 5;     // cells around the far end of a gate
constexpr int kStepBack = 8;    // cells: beyond the reach of the stored cell of an entrance
constexpr int kLooksHeld = 40;  // looks in a row on one cell (about four a second) before he goes back
constexpr int kLooksBack = 80;  // looks at most on the way back

}  // namespace

bool GateRetreat::walks_back(const game::CellPos& hero) {
    if (start_.x < 0) start_ = stood_ = hero;
    if (back_) {
        back_ = cells(hero.x, hero.y, stood_.x, stood_.y) < kStepBack && ++looks_ < kLooksBack;
        if (!back_) stood_ = hero, looks_ = 0;
        return back_;
    }
    if (hero.x != stood_.x || hero.y != stood_.y) {
        stood_ = hero, looks_ = 0;
        return false;
    }
    if (++looks_ < kLooksHeld || cells(hero.x, hero.y, start_.x, start_.y) < kStepBack) return false;
    back_ = true, looks_ = 0;
    return true;
}

bool beyond_gate(const game::CellPos& at, const RouteStep& gate) {
    if (gate.verb != "gate" || gate.args.size() < 4) return false;
    const int tx = number(gate, 2), ty = number(gate, 3);
    return cells(number(gate, 0), number(gate, 1), tx, ty) > kTeleport && cells(at.x, at.y, tx, ty) <= kArrived;
}

size_t gate_taken_early(const RouteSection& section, size_t index, const game::CellPos& from, const game::CellPos& to) {
    static const std::set<std::string> skippable = {"hunt", "march", "walk", "area", "wait", "shot"};
    if (cells(from.x, from.y, to.x, to.y) <= kTeleport) return index;
    size_t next = index;
    while (next < section.steps.size() && skippable.count(section.steps[next].verb)) ++next;
    return next < section.steps.size() && beyond_gate(to, section.steps[next]) ? next : index;
}

bool only_leads_to(const RouteSection& section, size_t index, size_t gate) {
    static const std::set<std::string> way = {"march", "walk", "wait", "shot"};
    return std::all_of(section.steps.begin() + index, section.steps.begin() + gate,
                       [](const RouteStep& s) { return way.count(s.verb) > 0; });
}

}  // namespace sacred::flow
