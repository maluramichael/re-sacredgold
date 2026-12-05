#pragma once
// Items.pak (ITM v5): die Typtabelle aller Objekte (Figuren, Ausrüstung, Statics, Bäume, Effekte ...).
// Platz = globale Typnummer, auf die Static.PAK, Skripte, Spielstände und Weapon.pak verweisen.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp; OpenSacred docs/02-data-formats.md §6.1,
// openheilig formats/pak-containers.md "items.pak is not 140-byte stride"):
//   PAK-Kopf "ITM", 5, 32.768 Plätze; Verzeichnis 32.768 x {flags, offset, size}; size überall 128;
//   flags 2 bei den 17.408 belegten Plätzen, 0 bei den leeren; Sätze zu 128 Byte lückenlos ab 0x100 + 12 * n.
// Überlagerung (Items03.pak, gleicher Aufbau): ein belegter Satz mit Kategorie != 0 geht in den Platz, den
// sein +0x76 nennt; +0x08 und +0x66 werden um die Texturzahl der davor geladenen Texturarchive erhöht,
// +0x70 gelöscht (OpenSacred §6.1 nach Sacred.exe 0x429190). Erhöht werden nur Werte != 0 (0 heißt keine
// Textur; vermutet, in 2.28 ist +0x66 des einzigen Überlagerungssatzes 0).
// Feldnamen: OpenSacred §6.1 (dort mit Adressen der Exe belegt) und Aytackydln docs/game-file-formats.md
// "ItemsPakEntryModelDescLayout". Die Sätze bleiben roh, die Zugriffe lesen daraus, damit die Vererbung
// (apply_weapon_inheritance) ganze Sätze kopieren kann wie der Client.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

class WeaponTable;

struct ItemType {
    static constexpr size_t kSize = 128;

    std::array<uint8_t, kSize> raw{};
    bool used = false;  // Verzeichnis-Flag 2, durch Überlagerung oder Vererbung belegt

    ByteView view() const { return {raw.data(), raw.size()}; }

    uint32_t flags_word() const { return view().read<uint32_t>(0x00); }  // +0x00 als u32: Zeichenlisten-Bits
    uint8_t kind() const { return raw[0x00]; }        // Art: 2 Figuren/Ausrüstung, 9 Statics, 25 Bäume/Mauern ...
    uint8_t item_class() const { return raw[0x01]; }  // für Figuren 1 Held/NPC, 5 Ausrüstung
    uint8_t subclass() const { return raw[0x02]; }
    uint32_t mini_atlas() const { return view().read<uint32_t>(0x04); }   // texture.pak-Atlas der Miniaturen
    uint32_t texture() const { return view().read<uint32_t>(0x08); }      // texture.pak-Satz des Modells, 0 keiner
    uint32_t color() const { return view().read<uint32_t>(0x0C); }        // Aytackydln: ARGB (vermutet)
    uint32_t sprite() const { return view().read<uint32_t>(0x10); }       // mixed.pak-Satz, 0 keiner
    uint32_t hit_size() const { return view().read<uint32_t>(0x14); }     // Größe für Pfeiltreffer (0 heißt 50)
    uint16_t weapon_index() const { return view().read<uint16_t>(0x18); } // Zeile in Weapon.pak (vom Lader gesetzt)
    uint16_t creature_index() const { return view().read<uint16_t>(0x1A); }  // Zeile in Creature.pak (vom Lader)
    uint32_t book_text() const { return view().read<uint32_t>(0x1C); }    // Aytackydln: Buchtext
    uint32_t resource_id() const { return view().read<uint32_t>(0x20); }  // eigene Kennung, Name = Text(Zahl)
    uint32_t sound_profile() const { return view().read<uint32_t>(0x24); }  // sndProfiles.pak-Platz
    uint8_t category() const { return raw[0x2E]; }    // 3 Kreaturen, 5 Waffen, 6 Rüstung, 8 Ringe, 9 Tränke ...
    uint16_t light_radius() const { return view().read<uint16_t>(0x32); }  // bei Flag 0x20000: Lichtradius
    std::string name() const { return view().read_string(0x37, 32); }    // Modell- oder Editorname, Latin-1
    float angle() const { return view().read<float>(0x57); }             // Blickwinkel in Grad beim Erzeugen
    uint16_t shadow_cell() const { return view().read<uint16_t>(0x5B); }  // Zelle in SHADOW_TREE00
    int16_t shadow_x() const { return view().read<int16_t>(0x5D); }
    int16_t shadow_y() const { return view().read<int16_t>(0x5F); }
    uint8_t shadow_shape() const { return raw[0x63]; }  // 0 Rechteck, sonst schräg
    uint16_t shadow_size() const { return view().read<uint16_t>(0x64); }
    uint32_t effect_texture() const { return view().read<uint32_t>(0x66); }
    uint8_t gib_set() const { return raw[0x6F]; }       // Blutfarbe/Teile beim Zerplatzen
    uint32_t model_index() const { return view().read<uint32_t>(0x70); }  // Zwischenspeicher Models.tmp
    uint16_t overlay_slot() const { return view().read<uint16_t>(0x76); }  // Zielplatz in Überlagerungen

    void set_u16(size_t off, uint16_t v);
    void set_u32(size_t off, uint32_t v);
};

class ItemTable {
public:
    static constexpr uint32_t kSlots = 32768;

    ItemTable() = default;
    static ItemTable load(const std::string& path);  // Items.pak

    // Legt eine Überlagerung (Items0n.pak) auf, Rückgabe: Zahl der übernommenen Sätze.
    size_t apply_overlay(const std::string& path, uint32_t texture_offset);

    size_t size() const { return types_.size(); }
    size_t used_count() const;
    const ItemType& operator[](size_t i) const { return types_[i]; }
    ItemType& at(size_t i);
    const std::vector<ItemType>& types() const { return types_; }

private:
    std::vector<ItemType> types_;
};

struct InheritanceStats {
    size_t stamped = 0;         // Weapon.pak-Zeilen, deren Index in +0x18 des Typs steht
    size_t resource_fixes = 0;  // +0x20 != 0 und != Typ, auf den Typ gesetzt
    size_t inherited = 0;       // Sätze, die vom Elterntyp kopiert wurden
    size_t created = 0;         // davon vorher leere Plätze
};

// Vererbungsdurchlauf des Laders (openheilig formats/pak-containers.md "Generated weapon definitions",
// Gold 0x00434100 und 0x004257A0; OpenSacred §6.2 und docs/re/items.md "A pass: what it makes"):
//  1. Jede Weapon.pak-Zeile i schreibt i nach +0x18 ihres Typs (id +0x80).
//     Mit loader_fixes zusätzlich: ein +0x20 != 0 wird zum eigenen Typ, Typ 4053 bekommt Kategorie 6.
//  2. In Dateireihenfolge, einmal, nicht rekursiv: jede Zeile mit Elterntyp kopiert die ganzen 128 Byte des
//     Eltern-Satzes in ihren Typ, behält aber +0x18 und +0x20; ein behaltenes +0x20 von 0 wird der eigene Typ.
//     Beide Typen müssen in 1..32351 liegen.
// loader_fixes folgt openheilig; OpenSacred §6.1 beschreibt die Kennungskorrektur dagegen nur für die Typen
// 32 bis 713 in einem späteren Durchlauf (0x429950). Offen, siehe docs/module-gamedata.md.
InheritanceStats apply_weapon_inheritance(ItemTable& items, const WeaponTable& weapons, bool loader_fixes = true);

}  // namespace sacred
