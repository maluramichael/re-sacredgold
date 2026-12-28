#include "flow/autopilot_gates.h"

#include <set>
#include <string>

#include "flow/autopilot_sight.h"
#include "flow/autopilot_text.h"

namespace sacred::flow {
namespace {

constexpr int kTeleport = 30;  // cells: farther from one look to the next is no walk
constexpr int kArrived = 5;    // cells around the far end of a gate

}  // namespace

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

}  // namespace sacred::flow
