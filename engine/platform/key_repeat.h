#pragma once
// The repeat of one held key: it acts on the press (the caller does that), again after 400 ms and then every 50 ms. The
// times are tick_ms() values, which wrap after 49.7 days: 32 bit on every platform, and only their difference counts.
#include <cstdint>

namespace sacred {

class KeyRepeat {
public:
    // The key went down: that press acts by itself, the next action comes after the delay.
    void press(uint32_t now) { next_ = now + kDelayMs; }
    // Asked while the key is held. true: act on the key now.
    bool due(uint32_t now) {
        if (int32_t(now - next_) < 0) return false;
        next_ = now + kIntervalMs;
        return true;
    }

private:
    static constexpr uint32_t kDelayMs = 400;
    static constexpr uint32_t kIntervalMs = 50;
    uint32_t next_ = 0;
};

}  // namespace sacred
