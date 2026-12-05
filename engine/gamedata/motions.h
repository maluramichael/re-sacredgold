#pragma once
// MOTIONS.PAK (MHP v1): Parameter der Bewegungen (Animationen) aus models.pak.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp; OpenSacred docs/02-data-formats.md
// §4.2 "MOTIONS.PAK"): PAK-Kopf "MHP", 1, u32 3.423, kein Verzeichnis, 3.423 x 198 Byte ab 0x100.
//   +0x00 u16 Index, +0x02 u16 0, +0x04 u16 Index, +0x06 u16 v (0 außer in einem Satz),
//   +0x46 f32[4], +0x62 f32[9], +0xBE u16 (0 außer in zwei Sätzen), alles andere 0 (belegt: kein Satz hat
//   außerhalb dieser Felder ein Byte != 0).
// Der Satz ist eine Kopie von MotionDesc[0x42:0x100]; Satzoffset o entspricht MotionDesc o + 0x3A. Damit ist
// floats_62[0] der eigene Geschwindigkeitsfaktor der Bewegung und floats_62[1], [2] die Trefferzeitpunkte
// eines Angriffs als Anteil der Bewegung (OpenSacred, dort im Client belegt). Die übrigen Werte sind
// vermutlich Ereigniszeitpunkte (Schritte, Geräusche).
// Die Namen der Bewegungen stehen nicht hier, sondern in den MotionDesc-Köpfen von models.pak (Paket Modelle).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

struct MotionParams {
    static constexpr size_t kSize = 198;

    uint16_t index = 0;        // +0x00
    uint16_t word_02 = 0;      // +0x02
    uint16_t index2 = 0;       // +0x04
    uint16_t value_06 = 0;     // +0x06
    float floats_46[4] = {};   // +0x46 = MotionDesc +0x80 (Gehen/Laufen nutzen [0], [1])
    float floats_62[9] = {};   // +0x62 = MotionDesc +0x9C
    uint16_t word_be = 0;      // +0xBE

    std::array<uint8_t, kSize> raw{};

    float speed_factor() const { return floats_62[0]; }
    float hit_fraction(int i) const { return floats_62[1 + i]; }  // i = 0, 1

    static MotionParams parse(ByteView rec);
};

class MotionTable {
public:
    MotionTable() = default;
    static MotionTable load(const std::string& path);
    static MotionTable parse(ByteView file);

    size_t size() const { return records_.size(); }
    const std::vector<MotionParams>& records() const { return records_; }
    const MotionParams& operator[](size_t i) const { return records_[i]; }

private:
    std::vector<MotionParams> records_;
};

}  // namespace sacred
