#pragma once
// World/Triggers.PAK (TRG v1): Auslöser der Welt (Türen, Gebäudezustände).
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp; OpenSacred docs/02-data-formats.md
// §5.5 "Triggers.PAK"; openheilig formats/pak-containers.md "Not this format"):
//   PAK-Kopf "TRG", 1, u32 2.268; bei 0x100 ein einziger Verzeichniseintrag {136, 0x10C, 36.288} für die
//   ganze Tabelle (nicht ein Eintrag je Satz, deshalb nicht über PakFile gelesen);
//   ab 0x10C 2.268 x 16 Byte: u32 id (= Platz), u16 16, u16 lo, u16 hi (0..15), u16 Zustand (1), u32 0.
//   Leere Plätze sind 16 Nullbytes, 1.246 belegt.
// hi << 16 | lo ist ein 20-Bit-Wert (6.102 bis 1.035.146), vermutlich ein Static.PAK-Index (OpenSacred:
// Hypothese). Das Wort +0x0A ist im Client der Zustand (Tür offen in Bit 0, Gebäudezustand als Bitmaske),
// +0x04 bekommt zur Laufzeit Bit 0x2000, wenn ein Held die Tür bedient (OpenSacred, im Client belegt).
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

struct Trigger {
    static constexpr size_t kSize = 16;

    uint32_t id = 0;       // +0x00
    uint16_t word_04 = 0;  // +0x04 in der Datei 16
    uint16_t lo = 0;       // +0x06
    uint16_t hi = 0;       // +0x08
    uint16_t state = 0;    // +0x0A in der Datei 1
    uint32_t tail = 0;     // +0x0C in der Datei 0
    bool used = false;     // nicht 16 Nullbytes

    uint32_t value() const { return (uint32_t(hi) << 16) | lo; }
};

class TriggerTable {
public:
    TriggerTable() = default;
    static TriggerTable load(const std::string& path);
    static TriggerTable parse(ByteView file);

    size_t size() const { return triggers_.size(); }
    size_t used_count() const;
    const std::vector<Trigger>& triggers() const { return triggers_; }
    const Trigger& operator[](size_t i) const { return triggers_[i]; }
    // Der einzige Verzeichniseintrag (flags, offset, size).
    uint32_t dir_flags = 0, dir_offset = 0, dir_size = 0;

private:
    std::vector<Trigger> triggers_;
};

}  // namespace sacred
