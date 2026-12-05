#include "gamedata/sound_profiles.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "assets/pak.h"

namespace sacred {

std::vector<uint16_t> SoundProfileRecord::variants(int group) const {
    std::vector<uint16_t> out;
    if (group < 0 || group >= 8) return out;
    for (uint16_t id : groups[group])
        if (id != 0 && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    return out;
}

SoundProfileTable SoundProfileTable::load(const std::string& path) {
    PakFile pak(path);
    if (pak.magic() != "SPF" || pak.version() != 1)
        throw std::runtime_error("sndProfiles: unerwartete Kennung " + pak.magic());
    SoundProfileTable t;
    t.profiles_.resize(pak.count());
    for (uint32_t i = 0; i < pak.count(); ++i) {
        const PakEntry& e = pak.entry(i);
        if (e.offset == 0 || e.size != SoundProfileRecord::kSize) continue;
        SoundProfileRecord& p = t.profiles_[i];
        pak.read(e.offset, p.raw.data(), SoundProfileRecord::kSize);
        ByteView v(p.raw.data(), p.raw.size());
        p.name = v.read_string(0, 32);
        p.defined = v.read<uint32_t>(0x20);
        for (int g = 0; g < 8; ++g)
            for (int k = 0; k < 8; ++k) p.groups[g][k] = v.read<uint16_t>(0x38 + 2 * size_t(8 * g + k));
    }
    return t;
}

size_t SoundProfileTable::used_count() const {
    size_t n = 0;
    for (const SoundProfileRecord& p : profiles_) n += p.used() ? 1 : 0;
    return n;
}

int SoundProfileTable::find(const std::string& name) const {
    auto lower = [](std::string s) {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return s;
    };
    const std::string key = lower(name);
    for (size_t i = 0; i < profiles_.size(); ++i)
        if (profiles_[i].used() && lower(profiles_[i].name) == key) return static_cast<int>(i);
    return -1;
}

}  // namespace sacred
