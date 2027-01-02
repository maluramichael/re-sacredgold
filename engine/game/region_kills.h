#pragma once
// The kills that bring the boss of a region (docs/combat/region-bosses.md). Table 7 of Balance.bin gives each
// region its areas and a number of kills; every kill of the hero lowers the counter of the region the dead creature
// lies in (0x424250, 0x423CB0). Once below kFinalBattle the region calls its final battle: a line on the screen and the
// script function RegionCounterZero<n> (0x6197C6), which sets up the quest of the boss.
#include <cstdint>
#include <vector>

#include "gamedata/bin_tables.h"

namespace sacred::game {

class SaveReader;
class SaveWriter;

class RegionKills {
public:
    static constexpr uint32_t kFinalBattle = 1000;
    static constexpr int kNotCounted = 71;  // creature type 0x47 (0x4244AE)

    struct Counter {
        uint32_t remaining = 0;
        bool called = false;  // its final battle has begun
        uint8_t region = 0;   // n of RegionCounterZero<n>
    };
    struct Call {
        int region = 0;     // 0: nothing happens
        bool last = false;  // every region has called now
    };

    // The table has to outlive this; all counters start full.
    void start(const std::vector<BalanceRegion>& table);
    // The original never saves the counters, every start of its engine fills them (0x425290, 0x60D540).
    void set_forgets(bool on) { forgets_ = on; }

    Call count(int area, uint32_t kills = 1);
    // nullptr for an area without a counter.
    const Counter* of_area(int area) const;

    void write(SaveWriter& w) const;
    // Throws on broken data.
    static std::vector<Counter> read(SaveReader& r);
    // Regions the save does not know start full.
    void restore(const std::vector<Counter>& saved);

private:
    size_t index_of(int area) const;  // 0: none, the first row of the table is empty

    const std::vector<BalanceRegion>* table_ = nullptr;
    std::vector<Counter> counters_;
    bool forgets_ = false;
};

}  // namespace sacred::game
