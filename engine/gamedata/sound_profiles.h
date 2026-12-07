#pragma once
// sndProfiles.pak (SPF v1): Tonprofile, je Profil 8 Ereignisgruppen zu 8 sound.pak-Nummern.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp; OpenSacred docs/02-data-formats.md
// §10.1, Aytackydln docs/game-file-formats.md "SoundProfilePakEntryLayout"):
//   PAK-Kopf "SPF", 1, u32 8.192; Verzeichnis 8.192 x {35, offset, 184}; Sätze zu 184 Byte:
//   +0x00 char name[32] (leer: Platz unbenutzt, Satz ganz 0), +0x20 u32 1, +0x24 20 Byte 0,
//   +0x38 u16[8][8] sound.pak-Nummern: eine Gruppe wiederholt ihre Varianten reihum (a b c a b c a b) oder ist 0.
// Welche Gruppe welches Ereignis ist, hängt von der Profilart ab (Tabelle SND_* in der Exe, OpenSacred
// docs/re/sound.md); hier nur roh.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

struct SoundProfileRecord {
    static constexpr size_t kSize = 184;

    std::string name;            // +0x00
    uint32_t defined = 0;        // +0x20 1 bei benanntem Profil
    uint16_t groups[8][8] = {};  // +0x38
    std::array<uint8_t, kSize> raw{};

    bool used() const { return !name.empty(); }
    // Verschiedene Nummern einer Gruppe in der Reihenfolge des ersten Auftretens.
    std::vector<uint16_t> variants(int group) const;
};

class SoundProfileTable {
public:
    SoundProfileTable() = default;
    static SoundProfileTable load(const std::string& path);

    size_t size() const { return profiles_.size(); }
    size_t used_count() const;
    const std::vector<SoundProfileRecord>& profiles() const { return profiles_; }
    const SoundProfileRecord& operator[](size_t i) const { return profiles_[i]; }
    // Platz nach Name (Groß/Klein egal), -1 wenn keiner.
    int find(const std::string& name) const;

private:
    std::vector<SoundProfileRecord> profiles_;
};

}  // namespace sacred
