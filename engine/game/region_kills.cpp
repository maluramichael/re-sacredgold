#include "game/region_kills.h"

#include <algorithm>

#include "game/save_io.h"

namespace sacred::game {

namespace {

constexpr size_t kCounterBytes = 6;

}  // namespace

void RegionKills::start(const std::vector<BalanceRegion>& table) {
    table_ = &table;
    counters_.clear();
    for (const BalanceRegion& row : table) {
        Counter full;
        full.remaining = row.kills;
        full.region = row.index;
        counters_.push_back(full);
    }
}

size_t RegionKills::index_of(int area) const {
    if (!table_ || area <= 0) return 0;
    // The first row wins: area 16 stands in the desert and in the north (0x4244F0).
    for (size_t i = 1; i < table_->size(); ++i) {
        const uint8_t* areas = (*table_)[i].areas;
        if (std::find(areas, areas + 16, area) != areas + 16) return i;
    }
    return 0;
}

const RegionKills::Counter* RegionKills::of_area(int area) const {
    const size_t i = index_of(area);
    return i ? &counters_[i] : nullptr;
}

RegionKills::Call RegionKills::count(int area, uint32_t kills) {
    const size_t i = index_of(area);
    if (!i) return {};
    Counter& c = counters_[i];
    c.remaining -= (std::min)(c.remaining, kills);
    // At 0 the original calls nothing (0x423CEF); single kills never get there without passing the limit.
    if (c.called || c.remaining == 0 || c.remaining >= kFinalBattle) return {};
    c.called = true;
    const bool open = std::any_of(counters_.begin(), counters_.end(),
                                  [](const Counter& other) { return other.region != 0 && !other.called; });
    return {c.region, !open};
}

void RegionKills::write(SaveWriter& w) const {
    w.count(counters_.size());
    for (const Counter& c : counters_) {
        w.u8(c.region);
        w.u32(c.remaining);
        w.boolean(c.called);
    }
}

std::vector<RegionKills::Counter> RegionKills::read(SaveReader& r) {
    std::vector<Counter> saved(r.count(kCounterBytes));
    for (Counter& c : saved) {
        c.region = r.u8();
        c.remaining = r.u32();
        c.called = r.boolean();
    }
    return saved;
}

void RegionKills::restore(const std::vector<Counter>& saved) {
    if (!table_) return;
    start(*table_);
    if (forgets_) return;
    for (const Counter& s : saved)
        for (Counter& c : counters_)
            if (c.region != 0 && c.region == s.region) c = s;
}

}  // namespace sacred::game
