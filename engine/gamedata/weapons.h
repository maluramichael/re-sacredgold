#pragma once
// Weapon.pak (WPN v8): Ausrüstungstabelle mit den festen Werten jedes Item-Typs, der eine Waffe, Rüstung,
// ein Ring, Trank usw. ist.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp):
//   0x000 PAK-Kopf "WPN", 8, u32 Anzahl 4.883, kein Verzeichnis
//   0x100 Anzahl x 258 Byte (WeaponRecord), danach Anzahl x 64 Byte Reserve (in 2.28 alles 0).
//   Zwei parallele Tabellen statt 322-Byte-Sätzen: openheilig formats/pak-containers.md "Three corrections",
//   OpenSacred docs/02-data-formats.md §6.2.
// Felder 0x00..0x7F: Aytackydln docs/game-file-formats.md "SacredEquipmentLayout" und OpenSacred §6.2.
// Ab 0x80 liegt ein 130-Byte-Wertesatz (ItemValues) im selben Aufbau, den der Client für ein Item im Spiel
// führt (OpenSacred docs/re/items.md "Defects the community reports"); derselbe Satz steht auch in den
// Heldenvorlagen (hero_template.h).
// Name eines Satzes im Spiel: Text mit Kennung sacred_hash_number(id) (OpenSacred §6.2, belegt: 4.317 von
// 4.883 Kennungen haben einen Text).
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// 130-Byte-Wertesatz eines Items (Weapon.pak +0x80..+0x101, Inventar der Heldenvorlagen).
// Offsets relativ zum Satz; Namen nach OpenSacred docs/re/items.md, Ergänzungen nach Aytackydln.
struct ItemValues {
    static constexpr size_t kSize = 130;

    uint32_t type = 0;             // +0x00 Item-Typ (Platz in Items.pak)
    uint32_t flags = 0;            // +0x04 Bits 0-5, 22, 23 Heldenklassen; 8-15 Vorlagenwort 38; 16-19 Qualität
    uint32_t price = 0;            // +0x08
    uint8_t sockets[8] = {};       // +0x0C acht Sockel
    uint8_t required_level = 0;    // +0x14 verlangte Stufe (OpenSacred §6.2 "+0x94")
    uint8_t required[4] = {};      // +0x15..+0x18 verlangte Attribute (Aytackydln: Stärke, Geschick, Charisma, Widerstand)
    uint8_t level = 0;             // +0x19 eigene Stufe
    uint8_t skill = 0;             // +0x1A verlangte Fertigkeit
    uint8_t skill_level = 0;       // +0x1B deren Stufe
    uint16_t damage_min[4] = {};   // +0x1C physisch, Feuer, Magie, Gift
    uint16_t damage_max[4] = {};   // +0x24
    int16_t attack = 0;            // +0x2C Angriffswert A
    int16_t defense = 0;           // +0x2E Verteidigungswert D
    int16_t value_30 = 0;          // +0x30 bei Aytackydln "BW", Bedeutung offen
    int16_t resist[4] = {};        // +0x32 vier Widerstände
    uint16_t bonus_condition[8] = {};  // +0x3A Bedingung je Bonusplatz
    uint32_t bonus_effect[8] = {};     // +0x4A Effekt (untere 16 Bit), Byte 2 skalierendes Attribut
    int16_t bonus_value[8] = {};       // +0x6A Wert
    uint8_t legacy[7] = {};        // +0x7A Aytackydln "minOld[7]", in 2.28 offen
    uint8_t smith_level = 0;       // +0x81 Aytackydln "BlacksmithLevel"

    static ItemValues parse(ByteView v);  // v.size >= kSize
};

struct WeaponRecord {
    static constexpr size_t kSize = 258;
    static constexpr size_t kReserveSize = 64;

    float preview_scale = 0;          // +0x00 Aytackydln: Vorschau im Inventar
    float preview_rotation[3] = {};   // +0x04
    float preview_offset[3] = {};     // +0x10
    uint8_t width = 0;                // +0x1C Zellen im Inventar (1..4)
    uint8_t height = 0;               // +0x1D (1..5)
    uint8_t weapon_kind = 0;          // +0x1E Waffenart, wählt die Bewegungen (OpenSacred §6.2)
    uint8_t event_sets[4] = {};       // +0x1F..+0x22 Aytackydln: Treffer-, Parade-, Fehl-, "Lol"-Satz
    uint8_t set_number = 0;           // +0x23 Setnummer (schreibt der Client beim Laden von sets.bin, OpenSacred)
    uint32_t parent = 0;              // +0x24 Elterntyp für die Vererbung (items.h), 0 keiner
    std::string name;                 // +0x28 interner Name, Latin-1, bis 64 Byte (belegt: höchstens 48 Zeichen)
    uint32_t slot_default[6] = {};    // +0x68 Aytackydln "slotDefault[6]", in 2.28 überall 0
    ItemValues values;                // +0x80..+0x101

    std::array<uint8_t, kSize> raw{};
    std::array<uint8_t, kReserveSize> reserve{};

    uint32_t id() const { return values.type; }

    static WeaponRecord parse(ByteView rec, ByteView reserve);
};

class WeaponTable {
public:
    WeaponTable() = default;
    // Liest die Datei und legt vor dem Parsen tables/Weapon.csv der aktiven Mods darüber (table_fields.h).
    static WeaponTable load(const std::string& path);
    // Erwartet die ganze Datei.
    static WeaponTable parse(ByteView file);

    size_t size() const { return records_.size(); }
    const std::vector<WeaponRecord>& records() const { return records_; }
    const WeaponRecord& operator[](size_t i) const { return records_[i]; }
    // Satz nach Item-Typ (id, +0x80), nullptr wenn keiner.
    const WeaponRecord* find(uint32_t id) const;
    // Zeile in der Datei zum Item-Typ, -1 wenn keine.
    int index_of(uint32_t id) const;

private:
    std::vector<WeaponRecord> records_;
    std::unordered_map<uint32_t, int> by_id_;
};

}  // namespace sacred
