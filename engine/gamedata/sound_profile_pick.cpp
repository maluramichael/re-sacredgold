#include "gamedata/sound_profile_pick.h"
#include "platform/os.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace sacred {
namespace {

// Gruppennamen (OpenSacred docs/re/sound.md "Profile groups", openheilig install-inventory.md "Audio").
const char* const kGroupNames[6][kProfileGroups] = {
    {"APPROACH", "ATTACK", "NORMALHIT", "CRITICALHIT", "FOLLOW", "FOLLOW_HEROFLEE", "FLEE", "DEATH"},
    {"MISS", "HIT", "PARADE", "SHOOT", "DROP", "WOOSH", "RESERVED", "RESERVED"},
    {"ENVIRONMENT", "FOOTSTEP_GRASS", "FOOTSTEP_WATER", "FOOTSTEP_SNOW", "FOOTSTEP_SWAMP", "FOOTSTEP_STONE",
     "FOOTSTEP_SAND", "FOOTSTEP_WOOD"},
    {"USE", "OPEN", "KNOCK", "CLOSE", "RESERVED", "RESERVED", "RESERVED", "RESERVED"},
    {"PEACE", "NEARBY", "FIGHT", "JINGLE_DANGER", "JINGLE_FIGHT_NORMAL", "JINGLE_FIGHT_HARD", "JINGLE_FIGHT_OVER",
     "JINGLE_FIGHT_EASY"},
    {"SOUND00", "SOUND01", "SOUND02", "SOUND03", "SOUND04", "SOUND05", "SOUND06", "SOUND07"},
};

}  // namespace

bool SoundProfile::group_empty(int group) const {
    for (uint16_t id : ids[size_t(group & 7)])
        if (id) return false;
    return true;
}

std::vector<uint16_t> SoundProfile::variants(int group) const {
    std::vector<uint16_t> v;
    for (uint16_t id : ids[size_t(group & 7)])
        if (id && std::find(v.begin(), v.end(), id) == v.end()) v.push_back(id);
    return v;
}

const char* profile_group_name(ProfileKind kind, int group) {
    if (group < 0 || group >= kProfileGroups) return "?";
    return kGroupNames[int(kind)][group];
}

ProfileKind profile_kind(uint32_t index) {
    if (index == 1 || index == 2) return ProfileKind::Music;  // music, jingle_extension
    if (index >= 102 && index <= 114) return ProfileKind::Footsteps;
    if (index >= 500 && index < 600) return ProfileKind::Weapon;
    if (index >= 600 && index < 700) return ProfileKind::Object;
    if (index >= 1000) return ProfileKind::Creature;  // Heldenstimmen 1000-1016 und Kreaturen ab 2002
    return ProfileKind::Generic;                      // atmospot_waterfall, death, rain
}

const char* profile_kind_name(ProfileKind kind) {
    static const char* const names[] = {"Kreatur", "Waffe", "Schritte", "Objekt", "Musik", "allgemein"};
    return names[int(kind)];
}

SoundProfiles::SoundProfiles(const std::string& path) {
    PakFile pak(path);
    if (pak.magic() != "SPF") throw std::runtime_error("kein SPF-Archiv: " + path);
    slots_ = pak.count();
    for (uint32_t i = 0; i < pak.count(); ++i) {
        const PakEntry& e = pak.entry(i);
        if (e.offset == 0 || e.size < kRecordSize) continue;
        const std::vector<uint8_t> raw = pak.read(e.offset, kRecordSize);
        const ByteView r(raw.data(), raw.size());
        SoundProfile p;
        p.index = i;
        p.name = r.read_string(0, 32);
        if (p.name.empty()) continue;
        for (int g = 0; g < kProfileGroups; ++g)
            for (int s = 0; s < kProfileSlots; ++s)
                p.ids[size_t(g)][size_t(s)] = r.read<uint16_t>(0x38 + size_t(g * kProfileSlots + s) * 2);
        profiles_.push_back(std::move(p));
    }
}

const SoundProfile* SoundProfiles::at(uint32_t index) const {
    auto it = std::lower_bound(profiles_.begin(), profiles_.end(), index,
                               [](const SoundProfile& p, uint32_t i) { return p.index < i; });
    return it != profiles_.end() && it->index == index ? &*it : nullptr;
}

const SoundProfile* SoundProfiles::find(const std::string& name) const {
    for (const SoundProfile& p : profiles_)
        if (_stricmp(p.name.c_str(), name.c_str()) == 0) return &p;
    return nullptr;
}

}  // namespace sacred
