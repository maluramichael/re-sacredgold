#pragma once
// What re/clock.h lacks: the frequency of high_res_counter() and exact differences of two of its values.
#include <cstdint>

namespace sacred {

// Counts of re::high_res_counter() per second.
uint64_t high_res_frequency();

// Seconds from one counter value to a later one. The difference is taken in integers, so a small step stays exact
// however long the machine has been up.
inline double counter_seconds(uint64_t from, uint64_t to, uint64_t frequency) {
    return double(to - from) / double(frequency);
}

}  // namespace sacred
