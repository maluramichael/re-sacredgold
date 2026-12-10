#include "game/session_stats.h"

#include <algorithm>

namespace sacred::game {

void SessionStats::attach(events::Bus& bus) {
    *this = SessionStats();
    bus.subscribe([this](const events::Event& e) { on(e); });
}

void SessionStats::on(const events::Event& e) {
    if (const events::Kill* k = std::get_if<events::Kill>(&e)) {
        if (!k->by_hero) return;
        ++counts_.kills;
        counts_.bosses += k->boss ? 1 : 0;
        counts_.champions += k->champion ? 1 : 0;
    } else if (const events::ItemFound* i = std::get_if<events::ItemFound>(&e)) {
        ++counts_.items;
        loot_.push_front(LootEntry{i->type, i->quality, i->level, seconds_});
        if (loot_.size() > kLoot) loot_.pop_back();
    } else if (const events::GoldChanged* g = std::get_if<events::GoldChanged>(&e)) {
        if (g->after > g->before)
            counts_.gold_gained += int64_t(g->after - g->before);
        else
            counts_.gold_spent += int64_t(g->before - g->after);
    } else if (std::holds_alternative<events::HeroDeath>(e)) {
        ++counts_.deaths;
    } else if (std::holds_alternative<events::QuestSolved>(e)) {
        ++counts_.quests;
    }
}

void SessionStats::frame(double dt, int64_t dealt_total, int64_t taken_total) {
    seconds_ += dt;
    if (primed_) {
        const int64_t dealt = (std::max)(int64_t(0), dealt_total - last_dealt_);
        counts_.dealt += dealt;
        counts_.taken += (std::max)(int64_t(0), taken_total - last_taken_);
        if (dealt > 0) hits_.emplace_back(seconds_, dealt);
    }
    primed_ = true;
    last_dealt_ = dealt_total;
    last_taken_ = taken_total;
    while (!hits_.empty() && hits_.front().first <= seconds_ - kWindow) hits_.pop_front();
}

double SessionStats::dps() const {
    int64_t sum = 0;
    for (const auto& h : hits_) sum += h.second;
    return double(sum) / kWindow;
}

}  // namespace sacred::game
