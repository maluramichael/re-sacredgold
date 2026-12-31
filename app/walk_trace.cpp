#include "walk_trace.h"

#include <cmath>

#include "core/file.h"
#include "core/open_file.h"

namespace sacred {

bool WalkTrace::open(const std::string& path, int type) {
    close();
    type_ = type;
    last_.clear();
    frames_ = 0;
    file_.reset(open_file(path, "w"));
    return on();
}

void WalkTrace::close() {
    file_.reset();
}

void WalkTrace::line(int64_t ms, uint32_t id, const std::string& text) {
    std::string& last = last_[id];
    if (last == text) return;
    last = text;
    std::fprintf(file_.get(), "%lld %u %s fr=%lld\n", static_cast<long long>(ms), id, text.c_str(),
                 static_cast<long long>(frames_));
}

void WalkTrace::frame(game::GameSession& s, int64_t ms, int weapon_class, double cam_x, double cam_y) {
    if (!file_) return;
    ++frames_;
    const game::Hero& h = s.game().hero();
    const bool moving = h.gait != game::Gait::Stand;
    const int slot = (h.anim == game::Gait::Run ? 40 : h.anim == game::Gait::Walk ? 27 : 1) + weapon_class;
    const double speed = h.gait == game::Gait::Walk ? s.game().config().walk_speed : s.game().config().run_speed;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "p=%d,%d f=%d l=%u a=%d/0 g=%d s=%d t=%d,%d w=%u/%u v=%d m=%d/0 cam=%d,%d",
                  int(std::floor(h.x)), int(std::floor(h.y)), h.floor, h.building, moving ? 1 : 0, int(h.gait), slot,
                  int(std::floor(h.target_x)), int(std::floor(h.target_y)), unsigned(h.next), unsigned(h.way.size()),
                  moving ? int(speed) : 0, h.direct ? 1 : 0, int(cam_x), int(cam_y));
    line(ms, 1, buf);
    if (type_ < 0) return;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || c.type != type_) continue;
        std::snprintf(buf, sizeof(buf), "p=%d,%d f=%d l=0 a=%d/0 g=%d s=0 t=%d,%d w=%u/%u v=0 m=0/0",
                      int(std::floor(c.x)), int(std::floor(c.y)), c.floor, c.moving() ? 1 : 0, int(c.stride),
                      int(c.goto_x), int(c.goto_y), unsigned(c.next), unsigned(c.way.size()));
        line(ms, c.id, buf);
    }
}

}  // namespace sacred
