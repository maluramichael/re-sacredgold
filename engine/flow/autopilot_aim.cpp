#include "flow/autopilot_aim.h"

#include <algorithm>

#include "game/path.h"

namespace sacred::flow {

bool aim_at_cell(const GroundPick& ground, const game::CellPos& cell, float& x, float& y) {
    // Shares of the half tile (48 x 24 pixels at zoom 1), the middle first.
    static constexpr float kSpots[][2] = {{0, 0},       {0, 0.5f},     {0, -0.5f},    {0.5f, 0},      {-0.5f, 0},
                                          {0.4f, 0.4f}, {-0.4f, 0.4f}, {0.4f, -0.4f}, {-0.4f, -0.4f}, {0, 0.85f},
                                          {0, -0.85f},  {0.85f, 0},    {-0.85f, 0}};
    for (const auto& spot : kSpots) {
        const float px = x + spot[0] * 48.0f, py = y + spot[1] * 24.0f;
        game::CellPos under;
        if (!ground(px, py, under) || under.x != cell.x || under.y != cell.y) continue;
        x = px;
        y = py;
        return true;
    }
    return false;
}

namespace {

constexpr int kReach = 3;  // cells around the gate that are looked at
constexpr int kSide = 2 * kReach + 1;

bool same_cell(const game::CellPos& a, const game::CellPos& b) {
    return a.x == b.x && a.y == b.y;
}

// The cells around the gate he can stand on, without the gate itself.
std::vector<game::CellPos> cells_around(game::Terrain& t, const game::CellPos& gate, int floor) {
    std::vector<game::CellPos> out;
    for (int i = 0; i < kSide * kSide; ++i) {
        const game::CellPos c{gate.x + i % kSide - kReach, gate.y + i / kSide - kReach, floor};
        if (!same_cell(c, gate) && t.walkable(c.x, c.y, floor)) out.push_back(c);
    }
    return out;
}

// The way the hero takes in the original mode, in which the autopilot plays; empty: he does not get there.
std::vector<game::CellPos> way(game::Terrain& t, const game::CellPos& from, const game::CellPos& to) {
    game::PathOptions opt;
    opt.exe_search = true;
    const game::Path p = game::find_path(t, from, to, opt);
    return p.found && !p.partial ? p.cells : std::vector<game::CellPos>();
}

}  // namespace

std::vector<game::CellPos> cells_behind(game::Terrain& t, const game::CellPos& hero, const game::CellPos& gate) {
    const bool on_it = same_cell(hero, gate);
    std::vector<game::CellPos> out;
    for (const game::CellPos& c : cells_around(t, gate, hero.floor)) {
        if (same_cell(c, hero)) continue;
        const std::vector<game::CellPos> steps = way(t, hero, c);
        const bool over = std::any_of(steps.begin(), steps.end(), [&](const auto& s) { return same_cell(s, gate); });
        if (over || (on_it && !steps.empty())) out.push_back(c);
    }
    return out;
}

}  // namespace sacred::flow
