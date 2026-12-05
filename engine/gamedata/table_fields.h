#pragma once
// Benannte Felder der Tabellen Items.pak, Weapon.pak und Creature.pak für Mod-Tabellen (tables/<datei>.csv,
// mods/mod_set.h). Die Namen sind die der Zugriffe in items.h, weapons.h und creatures.h; Felder mit mehreren
// Werten bekommen "_0", "_1" ... (damage_min_0 = physischer Mindestschaden). Offsets gelten im Satz wie dort
// beschrieben (Weapon.pak: der 258-Byte-Satz, der Wertesatz ItemValues liegt ab +0x80).
// Für unbenannte Stellen gilt die Form "<typ>@<offset>" (u8@0x1e, i16@0x30, u32@0x84, f32@0x00).
//
// Eine Zelle wird nach dem Typ des Felds ausgewertet: Ganzzahlen dezimal oder 0x-hex (Bereich geprüft),
// f32 als Kommazahl mit Punkt, Text (Latin-1) wird auf die Feldlänge gekürzt und mit 0 aufgefüllt.
// Leere Zellen ändern nichts. Die Nummer (Spalte "id") ist bei Items der Platz, bei Weapon.pak der Item-Typ
// (+0x80), bei Creature.pak die Kennung (+0x00); die Nummernfelder selbst sind nicht änderbar.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sacred {

class ItemTable;

enum class FieldType : uint8_t { U8, I8, U16, I16, U32, I32, F32, Text };

struct TableField {
    std::string name;
    uint16_t offset = 0;
    FieldType type = FieldType::U8;
    uint8_t size = 1;  // Bytes (bei Text die Feldlänge)
};

// Felder je Tabelle ("items", "weapon", "creature"), leer bei unbekanntem Namen.
const std::vector<TableField>& table_fields(const std::string& table);

// Spalte auflösen (Name oder "<typ>@<offset>"); false mit *error, wenn unbekannt oder außerhalb von rec_size.
bool resolve_table_field(const std::string& table, const std::string& column, size_t rec_size, TableField* out,
                         std::string* error);
// Schreibt value in den Satz; false mit *error bei Müll oder Wert außerhalb des Typs.
bool write_table_field(uint8_t* rec, const TableField& f, const std::string& value, std::string* error);

// Mod-Zeilen der aktiven Mods auf die rohen Bytes einer ganzen Weapon.pak bzw. Creature.pak legen (vor dem
// Parsen) und auf die Items-Tabelle (nach Überlagerung und Vererbung, gamedata.cpp). Rückgabe: geänderte Sätze.
// Unbekannte Nummern und Spalten stehen im Log.
size_t apply_mod_rows_weapon(std::vector<uint8_t>& file);
size_t apply_mod_rows_creature(std::vector<uint8_t>& file);
size_t apply_mod_rows_items(ItemTable& items);

}  // namespace sacred
