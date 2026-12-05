#pragma once
// Creature.pak (CIF v0): Werte der Kreaturtypen.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp): PAK-Kopf "CIF", 0, u32 474, kein
// Verzeichnis, 474 x 86 Byte ab 0x100 (genau die Dateigröße).
// Felder nach openheilig formats/creature-pak.md (aus dem Schreiber der Verkaufsfassung, jedes Byte belegt)
// und OpenSacred docs/02-data-formats.md §6.2 (Rollen im Kampf). Belegt: in keinem Satz ist ein Flag-Bit
// außerhalb der sechs benannten gesetzt, die Kennungen sind eindeutig.
// Die Kennung ist zugleich der Items.pak-Platz des Modells; der Name ist der Text mit Kennung
// sacred_hash_number(id) (OpenSacred §8 "Missing names and lines", belegt: 449 von 474 haben einen).
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/bytes.h"

namespace sacred {

struct CreatureRecord {
    static constexpr size_t kSize = 86;
    // Flag-Bits (+0x06), Namen aus dem Schreiber (openheilig).
    static constexpr uint8_t kFly = 0x01, kBig = 0x02, kNoShadow = 0x10, kGhost = 0x20, kBanane = 0x40,
                             kKurve = 0x80;

    uint32_t id = 0;               // +0x00 auch Items.pak-Platz des Modells
    uint8_t creature_class = 0;    // +0x04 1 Held, 2 Monster, 3 NPC ... (1..15)
    uint8_t byte_05 = 0;           // +0x05 überall 0
    uint8_t flags = 0;             // +0x06
    uint8_t byte_07 = 0;           // +0x07 überall 0
    uint16_t exp_a = 0;            // +0x08 Erfahrung = a + Stufe * b
    uint16_t exp_b = 0;            // +0x0A
    uint8_t base[6] = {};          // +0x0C Stärke, Widerstand, Geschick, phys. Abwehr, mag. Abwehr, Charisma
    uint8_t bytes_12[2] = {};      // +0x12 überall 0
    uint8_t skills[2] = {};        // +0x14 Fertigkeiten
    uint8_t skills_extra[16] = {}; // +0x16 weitere Fertigkeitsbytes
    uint16_t speed_walk = 0;       // +0x26 Gehen (OpenSacred, im Client belegt; openheilig nur "SPEED a")
    uint16_t speed_run = 0;        // +0x28 Laufen
    uint8_t bonus_kind[6] = {};    // +0x2A Paare {Art, Ziel}
    uint8_t bonus_target[6] = {};
    uint8_t bonus_value[6] = {};   // +0x36
    uint8_t bonus_class[6] = {};   // +0x3C Gegnerklasse, gegen die der Bonus gilt (0 alle)
    uint8_t damping[4][5] = {};    // +0x42 Dämpfung in Prozent je Schadensart (phys., Feuer, Magie, Gift) und Schwierigkeit

    std::array<uint8_t, kSize> raw{};

    static CreatureRecord parse(ByteView rec);
};

class CreatureTable {
public:
    CreatureTable() = default;
    // Liest die Datei und legt vor dem Parsen tables/Creature.csv der aktiven Mods darüber (table_fields.h).
    static CreatureTable load(const std::string& path);
    static CreatureTable parse(ByteView file);

    size_t size() const { return records_.size(); }
    const std::vector<CreatureRecord>& records() const { return records_; }
    const CreatureRecord& operator[](size_t i) const { return records_[i]; }
    const CreatureRecord* find(uint32_t id) const;

private:
    std::vector<CreatureRecord> records_;
    std::unordered_map<uint32_t, size_t> by_id_;
};

}  // namespace sacred
