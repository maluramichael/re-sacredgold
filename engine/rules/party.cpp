#include "rules/party.h"

#include <algorithm>
#include <cmath>

namespace sacred::rules {

uint32_t party_pool(const Balance& b, uint32_t total, int members) {
    if (members <= 1) return total;
    const float bonus = b.valid() ? b.f(bal::Teambonus) : 1.0f;
    float f = 1.0f;
    for (int i = 0; i < (std::min)(members - 1, 3); ++i) f *= bonus;
    if (!(f > 0.0f) || !std::isfinite(f)) f = 1.0f;
    return uint32_t(double(total) * double(f));
}

std::vector<uint32_t> party_shares(uint32_t pool, const std::vector<int>& levels) {
    std::vector<uint32_t> out(levels.size(), 0);
    if (levels.size() == 1) {
        out[0] = pool;
        return out;
    }
    double sum = 0;
    std::vector<double> w(levels.size());
    for (size_t i = 0; i < levels.size(); ++i) {
        const double l = double((std::max)(1, levels[i])) + 9.0;
        w[i] = l * l;
        sum += w[i];
    }
    // Mindestens 1 je Mitglied, wie die Tötung allein mindestens 1 gibt (kill_experience): sonst ginge bei kleinen
    // Töpfen (Stufe 1) jeder leer aus.
    for (size_t i = 0; i < levels.size(); ++i) out[i] = (std::max)(1u, uint32_t(double(pool) * w[i] / sum));
    return out;
}

}  // namespace sacred::rules
