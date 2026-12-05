#pragma once
// PAK/sndProfiles.pak: Tonprofile, je Profil 8 Ereignisgruppen mit je 8 Ton-Kennungen (Varianten).
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_audio.cpp; Formatwissen aus OpenSacred
// docs/02-data-formats.md §10.1 und openheilig formats/install-inventory.md "Audio"):
//   PAK-Container "SPF" Version 1, 8.192 Verzeichnisplätze, alle mit flags 35 und size 184, die
//   Datensätze liegen der Reihe nach hinter dem Verzeichnis (Datei = 0x100 + 8.192 x (12 + 184) Bytes).
//   Datensatz 184 Bytes:
//     0x00 char[32] Name (Latin-1, z. B. "music", "footsteps_hero_male", "gehirnfüssler"), leer = unbelegt
//     0x20 u32      1 bei allen belegten Datensätzen
//     0x24 u16[10]  immer 0
//     0x38 u16[8][8] Gruppe x Platz: Ton-Kennung (sound.pak-Platz oder Musik-Kennung, 0 = leer)
//   175 Datensätze belegt, 2.355 verschiedene Kennungen von 100 bis 21.613. 2.253 davon liegen in
//   sound.pak (alle WAV), 88 sind Musik unter mp3/ (music_table.h), 14 fehlen ganz (THIEF_FLEE01-08,
//   THIEF_FOLLOW01-06 aus "soldier_snd"; das Original überspringt sie vermutlich still, OpenSacred §10.2).
//   Eine Gruppe ist leer oder ganz gefüllt; ihre Varianten wiederholen sich der Reihe nach, bis die 8 Plätze
//   voll sind (3 Varianten: a b c a b c a b). Einzige Ausnahme: zombie02_snd (2017) Gruppe 1 mit
//   11025 11025 11026 11027 11028 11025 11025 11026.
//
// Auswahl einer Variante: das Original nimmt Platz rand() & 7 der Gruppe (OpenSacred docs/re/sound.md,
// "The fight's sounds", Funktion 0x4261D0 der GOG-Exe); durch die Wiederholung kommen frühe Varianten
// etwas häufiger.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/pak.h"

namespace sacred {

constexpr int kProfileGroups = 8;
constexpr int kProfileSlots = 8;

struct SoundProfile {
    uint32_t index = 0;  // Verzeichnisplatz
    std::string name;
    std::array<std::array<uint16_t, kProfileSlots>, kProfileGroups> ids{};

    bool group_empty(int group) const;
    // Verschiedene Kennungen der Gruppe in Reihenfolge des ersten Auftretens.
    std::vector<uint16_t> variants(int group) const;
    // Wie das Original: Platz (random & 7). 0, wenn die Gruppe leer ist.
    uint16_t pick(int group, uint32_t random) const { return ids[size_t(group & 7)][random & 7]; }
};

// Art eines Profils, bestimmt die Namen der 8 Gruppen.
enum class ProfileKind : uint8_t { Creature, Weapon, Footsteps, Object, Music, Generic };

// Gruppennamen je Art: Tabelle der GOG-Exe bei VA 0x9D6908 (49 Einträge, sechs Sätze zu acht und SND_MAX),
// übernommen aus OpenSacred docs/re/sound.md "Profile groups" und openheilig install-inventory.md "Audio".
const char* profile_group_name(ProfileKind kind, int group);
// Art nach Verzeichnisplatz. Vermutet aus der Platzvergabe (OpenSacred §10.1: 1 music, 2 jingle_extension,
// 10 atmospot, 100-114 allgemein und Schritte, 500-516 Waffen, 600-611 Objekte, 1000-1016 Heldenstimmen,
// ab 2002 Kreaturen) und den Namen; welcher Satz für 1000-1016 gilt, ist nicht belegt.
ProfileKind profile_kind(uint32_t index);
const char* profile_kind_name(ProfileKind kind);

class SoundProfiles {
public:
    static constexpr size_t kRecordSize = 184;

    explicit SoundProfiles(const std::string& path);

    uint32_t slots() const { return slots_; }
    // Belegte Profile aufsteigend nach Platz.
    const std::vector<SoundProfile>& profiles() const { return profiles_; }
    // nullptr, wenn der Platz leer ist.
    const SoundProfile* at(uint32_t index) const;
    const SoundProfile* find(const std::string& name) const;

private:
    uint32_t slots_ = 0;
    std::vector<SoundProfile> profiles_;
};

}  // namespace sacred
