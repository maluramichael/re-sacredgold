#pragma once
// Modell- und Bewegungsarchiv PAK/models.pak (MDL v3) und Zusatzarchiv PAK/models03.pak.
//
// Formatwissen aus OpenSacred docs/02-data-formats.md §4.1, belegt an allen 4.993 + 4 Einträgen
// durch tests/test_model.cpp:
//   Kopf 0x000 "MDL" v3, +0x04 u32 Anzahl, +0x08 u32 Modelle, +0x0C u32 Bewegungen,
//        +0x10 u32 1194 (Größe ModelDesc), +0x14 u32 256 (Größe MotionDesc), +0x18 u32 X (Bedeutung offen)
//   Verzeichnis ab 0x100 wie alle PAK (pak.h): erst alle Modelle (Flag 0x40), dann alle Bewegungen (0x41).
//   Eintrag = Beschreibung (ModelDesc oder MotionDesc), direkt dahinter eine vollständige Granny-1.2b-Datei.
//   Gemeinsamer Anfang der Beschreibung: char[32] Name, u32 0xFF, u32 Datenoffset (absolut), u32 Datengröße,
//   u16 Flags (3 Modell, 5 Bewegung, 0 Platzhalter). Der Name kann 33 Zeichen haben und das 0xFF-Wort
//   überschreiben (VAMP_WEAPON_SWORDLONG_2HANDED.GRN), er wird auf 32 Zeichen gekürzt.
//   ModelDesc +0x70: 256 x u32 Bewegungsplätze (Ordinalzahl der Bewegung im selben Archiv, 0 = keine),
//   +0x470: 3 x f32 Eigenmaßstab des Modells (Granny skaliert Modell und Bewegungen damit).
//
// Mods (mods/mod_set.h): models/<Name ohne .GRN>.grn im aktiven ModSet ersetzt die Granny-Datei des Eintrags
// gleichen Namens (Modell oder Bewegung); Beschreibung, Bewegungsplätze und Maßstab bleiben die des Archivs.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "assets/pak.h"

namespace sacred {

struct MdlEntry {
    std::string name;
    bool is_model = false;   // Verzeichnis-Flag 0x40 (Modell) oder 0x41 (Bewegung)
    uint32_t dir_flags = 0;  // Flag aus dem Verzeichnis
    uint32_t offset = 0;     // Beginn der Beschreibung in der Datei
    uint32_t dir_size = 0;   // Größe laut Verzeichnis (Modell 1194 + 2 x Daten, Bewegung 256 + Daten)
    uint32_t marker = 0;     // u32 nach dem Namen, 0xFF (bei 33 Zeichen überschrieben)
    uint32_t data_offset = 0;
    uint32_t data_size = 0;  // Länge der Granny-Datei, 0 bei den Platzhaltern
    uint16_t flags = 0;      // 3 Modell, 5 Bewegung, 0 Platzhalter
    // Nur Modelle:
    std::vector<uint32_t> slots;  // 256 Bewegungsplätze, Ordinalzahl der Bewegung im selben Archiv
    float scale[3] = {1, 1, 1};   // ModelDesc +0x470
};

class ModelPak {
public:
    static constexpr uint32_t kModelDescSize = 1194;
    static constexpr uint32_t kMotionDescSize = 256;

    explicit ModelPak(const std::string& path);

    const PakFile& pak() const { return pak_; }
    uint32_t count() const { return uint32_t(entries_.size()); }
    uint32_t model_count() const { return models_; }
    uint32_t motion_count() const { return motions_; }
    uint32_t model_desc_size() const { return model_desc_size_; }
    uint32_t motion_desc_size() const { return motion_desc_size_; }
    uint32_t header_x() const { return header_x_; }
    const MdlEntry& entry(uint32_t i) const;

    // Eintragsnummer der Bewegung mit dieser Ordinalzahl (Wert eines Bewegungsplatzes), -1 wenn außerhalb.
    int motion_entry(uint32_t ordinal) const;
    // Erster Eintrag mit diesem Namen (Groß-/Kleinschreibung egal, ".GRN" darf fehlen), -1 wenn keiner.
    // Modelle gewinnen in Archivreihenfolge den ersten Treffer (openheilig formats/granny-grn.md,
    // "From the texture name to the pak entry": Modellnamen werden vorwärts eingetragen).
    int find(const std::string& name, bool models = true) const;

    // Liest die Granny-Datei des Eintrags (leer bei Platzhaltern), bei einem Mod-Ersatz dessen Datei.
    std::vector<uint8_t> read_grn(uint32_t i) const;
    bool replaced(uint32_t i) const { return loose_.find(i) != loose_.end(); }
    size_t replaced_count() const { return loose_.size(); }

private:
    PakFile pak_;
    std::map<uint32_t, std::string> loose_;  // Eintrag -> Ersatzdatei aus einem Mod
    uint32_t models_ = 0, motions_ = 0, model_desc_size_ = 0, motion_desc_size_ = 0, header_x_ = 0;
    std::vector<MdlEntry> entries_;
};

}  // namespace sacred
