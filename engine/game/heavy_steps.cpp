#include "game/heavy_steps.h"

#include <cmath>
#include <cstdlib>
#include <utility>

#include "game/session.h"

namespace sacred::game {

namespace {

// The original moves only the creatures of the hero's sector and the eight about it.
bool about_hero(const Creature& c, const Hero& h) {
    return c.floor == h.floor && std::abs((c.cell_x() >> 6) - (h.cell_x() >> 6)) <= 1 &&
           std::abs((c.cell_y() >> 6) - (h.cell_y() >> 6)) <= 1;
}

}  // namespace

bool motion_passed(double from, double to, double at) {
    return from <= to ? (from < at && at <= to) : (at > from || at <= to);
}

void HeavySteps::update(GameSession& s) {
    std::map<uint32_t, double> seen;
    for (const Creature& c : s.population().creatures()) {
        if (c.type != kBigDemon || c.gone || !c.moving() || !about_hero(c, s.game().hero())) continue;
        const FightMotion gait = c.stride == Stride::Run ? FightMotion::Run : FightMotion::Walk;
        const MotionTiming m = s.combat().timing(c.type, gait, 0, 0);
        if (!m.valid) continue;
        const double share = std::fmod(c.clip_time, m.duration) / m.duration;
        const auto before = share_.find(c.id);
        if (before != share_.end())
            for (const float foot : m.feet)
                if (motion_passed(before->second, share, foot)) s.shake().jolt(18, "a big demon's step");
        seen[c.id] = share;
    }
    share_ = std::move(seen);
}

}  // namespace sacred::game
