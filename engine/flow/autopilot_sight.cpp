#include "flow/autopilot_sight.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"

namespace sacred::flow {

int cells(int ax, int ay, int bx, int by) {
    return (std::max)(std::abs(ax - bx), std::abs(ay - by));
}

bool clear_of_enemies(game::GameSession& s, int cx, int cy, int radius) {
    for (const game::Creature& c : s.population().creatures())
        if (!c.gone && cells(c.cell_x(), c.cell_y(), cx, cy) <= radius && s.combat().attackable(c.id)) return false;
    return true;
}

bool engaged(game::GameSession& s, uint32_t id) {
    const game::CreatureFight* f = s.combat().fight(id);
    return f && (f->phase == game::CreatureFight::Phase::Engaged || f->phase == game::CreatureFight::Phase::Strike);
}

const game::Creature* creature_by_id(game::GameSession& s, uint32_t id) {
    for (const game::Creature& c : s.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

const game::WorldObject* object_by_id(game::GameSession& s, uint32_t id) {
    for (const game::WorldObject& o : s.population().objects())
        if (o.id == id && !o.gone) return &o;
    return nullptr;
}

uint32_t attacker(game::GameSession& s, int radius) {
    const game::Hero& h = s.game().hero();
    uint32_t best = 0;
    int best_health = 0;
    double best_d = 0;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || c.floor != h.floor || cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) > radius) continue;
        if (!engaged(s, c.id) || !s.combat().attackable(c.id)) continue;
        const int health = s.combat().fight(c.id)->health;
        const double d = std::hypot(c.x - h.x, c.y - h.y);
        if (!best || health < best_health || (health == best_health && d < best_d))
            best = c.id, best_health = health, best_d = d;
    }
    return best;
}

uint32_t blocker(game::GameSession& s, int radius, const std::set<uint32_t>& refused) {
    const game::Hero& h = s.game().hero();
    uint32_t best = 0;
    double best_d = 1e18;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || !c.hostile || c.floor != h.floor || refused.count(c.id) ||
            cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) > radius || !s.combat().attackable(c.id))
            continue;
        const double d = std::hypot(c.x - h.x, c.y - h.y);
        if (d < best_d) best_d = d, best = c.id;
    }
    return best;
}

std::vector<game::CellPos> enemies(game::GameSession& s) {
    std::vector<game::CellPos> out;
    for (const game::Creature& c : s.population().creatures())
        if (!c.gone && c.hostile && s.combat().attackable(c.id)) out.push_back({c.cell_x(), c.cell_y(), c.floor});
    return out;
}

bool fights_friend(game::GameSession& s, uint32_t id) {
    return engaged(s, id) && s.combat().attackable(id) && s.combat().fight(id)->target;
}

uint32_t friends_foe(game::GameSession& s, int radius, const std::set<uint32_t>& refused) {
    const game::Hero& h = s.game().hero();
    uint32_t best = 0;
    int best_d = radius + 1;
    for (const game::Creature& c : s.population().creatures()) {
        const int d = cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y());
        if (!c.gone && c.floor == h.floor && d < best_d && !refused.count(c.id) && fights_friend(s, c.id))
            best_d = d, best = c.id;
    }
    return best;
}

int pursuers(game::GameSession& s, int radius) {
    const game::Hero& h = s.game().hero();
    int n = 0;
    for (const game::Creature& c : s.population().creatures())
        n += !c.gone && c.floor == h.floor && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= radius &&
             engaged(s, c.id) && s.combat().attackable(c.id);
    return n;
}

int giant_blow(game::GameSession& s, int radius) {
    const game::Hero& h = s.game().hero();
    const rules::CombatBlock& mine = s.character().block();
    const int hero_max_health = s.character().max_health();
    int most = 0;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || c.floor != h.floor || cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) > radius) continue;
        if (!engaged(s, c.id)) continue;
        const rules::CombatBlock& b = s.combat().fight(c.id)->block;
        if (!b.boss && b.max_health < 2 * hero_max_health) continue;
        double sum = 0;
        for (size_t k = 0; k < b.damage_max.size(); ++k)
            sum += rules::damage_after_resistance(float(b.damage_max[k]), float(mine.resistance[k]));
        most = (std::max)(most, int(sum));
    }
    return most;
}

}  // namespace sacred::flow
