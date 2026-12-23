#include "net/interpolation.h"

#include <algorithm>
#include <cmath>

namespace sacred::net {

void StateBuffer::clear() {
    samples_.clear();
    have_ms_ = false;
    last_recv_ = -1;
}

void StateBuffer::push(uint32_t sender_ms, const HeroNetState& s, double now) {
    if (!have_ms_) {
        have_ms_ = true;
        last_ms_ = sender_ms;
        sender_s_ = double(sender_ms) / 1000.0;
        offset_ = now - sender_s_;
    } else {
        const int32_t d = int32_t(sender_ms - last_ms_);
        if (d <= 0) return;  // älter oder gleich: verwerfen
        last_ms_ = sender_ms;
        sender_s_ += double(d) / 1000.0;
        const double off = now - sender_s_;
        // Kürzere Laufzeit sofort übernehmen, längere langsam (2 ms je Probe).
        if (off < offset_)
            offset_ = off;
        else
            offset_ += (std::min)(off - offset_, 0.002);
    }
    last_recv_ = now;
    samples_.push_back(Sample{sender_s_, s});
    while (samples_.size() > 64) samples_.pop_front();
}

bool StateBuffer::sample(double now, HeroNetState* out, double* speed) const {
    if (samples_.empty()) return false;
    if (speed) *speed = 0;
    const double rt = now - offset_ - delay;
    if (rt <= samples_.front().t) {
        *out = samples_.front().s;
        return true;
    }
    if (rt >= samples_.back().t) {
        *out = samples_.back().s;  // keine Vorausschätzung: lieber kurz stehen als zurückspringen
        return true;
    }
    for (size_t i = 1; i < samples_.size(); ++i) {
        const Sample& b = samples_[i];
        if (b.t < rt) continue;
        const Sample& a = samples_[i - 1];
        const double span = b.t - a.t;
        const double f = span > 1e-6 ? (rt - a.t) / span : 1.0;
        const double dx = double(b.s.x) - double(a.s.x), dy = double(b.s.y) - double(a.s.y);
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist > snap_distance || a.s.floor != b.s.floor) {
            *out = f < 0.5 ? a.s : b.s;
            return true;
        }
        *out = b.s;
        out->x = float(double(a.s.x) + dx * f);
        out->y = float(double(a.s.y) + dy * f);
        out->gait = a.s.gait;
        out->heading = a.s.heading;
        out->form = a.s.form;
        out->change = a.s.change;
        out->change_ms = a.s.change_ms;
        out->change_ms_len = a.s.change_ms_len;
        if (a.s.change == b.s.change && b.s.change_ms > a.s.change_ms)
            out->change_ms = uint16_t(a.s.change_ms + (b.s.change_ms - a.s.change_ms) * f);
        if (speed && span > 1e-6) *speed = dist / span;
        return true;
    }
    *out = samples_.back().s;
    return true;
}

}  // namespace sacred::net
