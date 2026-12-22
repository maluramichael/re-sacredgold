// Flight of the Daemon (art 1094, "Soaring Daemon"): while its effect holds she crosses water and chasms
// (Terrain::passable). Here is how it ends: landing, the search for land, and the health an overdue flight costs.
// Addresses of the exe per function, the whole picture in docs/combat/kampfkuenste.md "Flight of the Daemon".
#include <algorithm>
#include <cmath>
#include <vector>

#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/session.h"
#include "game/terrain.h"

namespace sacred::game {
namespace {

constexpr int kLandingRings = 5;        // 0x5880CB: she looks for land up to five cells away
constexpr double kOverdue = 1.0;        // each time she finds none, the flight lasts this much longer
constexpr double kDrainEvery = 0.5;     // 0x563491
constexpr double kCountDownFrom = 5.5;  // 0x89126C
constexpr uint32_t kSafeColor = 0xfff2ff00u;

}  // namespace

HeroArts::Effect* HeroArts::effect_of_flight() {
    for (Effect& e : effects_)
        if (e.key == kFlight) return &e;
    return nullptr;
}

bool HeroArts::over_the_void() const {
    const CellPos c = s_.game().hero().cell();
    return s_.game().flying() && !s_.terrain().walkable(c.x, c.y, c.floor);
}

bool HeroArts::on_building_cell() const {  // 0x635240
    const CellPos c = s_.game().hero().cell();
    const Cell* g = s_.terrain().ground(c.x, c.y);
    return g && (g->flags & 1);
}

void HeroArts::start_flight() {
    flight_ = Flight();
    flight_.cell = s_.game().hero().cell();
}

// Whoever takes the effect away only lets its time run out (0x5888F0): she still has to land.
void HeroArts::end_flight() {
    if (Effect* e = effect_of_flight()) e->until = (std::min)(e->until, now_);
}

// 0x5880CB..0x5884F3: down where she is, else onto a random cell of the nearest ring that has ground to walk on.
bool HeroArts::land() {
    Game& g = s_.game();
    const CellPos at = g.hero().cell();
    if (s_.terrain().walkable(at.x, at.y, at.floor)) return true;
    const std::vector<CellPos> ground = g.nearest_ground(kLandingRings);
    if (ground.empty()) return false;
    const CellPos& to = ground[c_.random().next() % ground.size()];
    g.stop();
    g.move_hero(cell_center_units(to.x), cell_center_units(to.y));
    return true;
}

// No land in reach: the flight goes on, and from now on a tenth of her health is gone every half second (effect 0x37,
// 0x563412..0x5634A2) until she lands or dies.
void HeroArts::strain() {
    if (!flight_.drain) {
        flight_.drain = c_.hero_health() / 10 + 1;
        flight_.next_drain = now_ + kDrainEvery;
    }
    if (now_ < flight_.next_drain) return;
    flight_.next_drain += kDrainEvery;
    c_.hero_drained(flight_.drain);
}

// 0x5635BF..0x563700: the last five seconds stand above her head, yellow over land, turning red over water.
void HeroArts::count_down(const Effect& e) {
    const double left = e.until - now_;
    const int second = int(std::lround(left));
    if (left >= kCountDownFrom || second < 1 || second == flight_.count) return;
    flight_.count = second;
    uint32_t color = kSafeColor;
    if (over_the_void()) {
        const double r = (std::max)(1.0, left);
        color = 0xff000000u | uint32_t(242 + int(13.0 / r)) << 16 | uint32_t(255 - int(255.0 / r)) << 8;
    }
    c_.number_on_hero(second);
    c_.numbers_.back().color = color;
}

void HeroArts::tick_flight() {
    Effect* e = effect_of_flight();
    if (!e || c_.hero_dead()) return;
    const CellPos at = s_.game().hero().cell();
    if (!(at == flight_.cell)) {
        flight_.cell = at;
        if (on_building_cell()) end_flight();  // 0x594C42
    }
    if (now_ >= e->until) {
        if (land()) return;  // the expired effect goes with the others
        e->until = now_ + kOverdue;
        flight_.count = 0;
        strain();
    } else if (flight_.drain) {
        strain();
    }
    e = effect_of_flight();
    if (e) count_down(*e);
}

}  // namespace sacred::game
