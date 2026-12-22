#pragma once
// Abfragen über die Zellen für Laufen, Wegsuche und Darstellung: Gebäude einer Zelle, Zelle eines Stockwerks,
// Begehbarkeit, Standhöhe, Wechsel der Ebene beim Betreten einer Zelle. Ohne Windows-Header.
//
// Belegt in der GOG-Exe laut OpenSacred docs/re/movement.md (dort "confirmed on the code"), hier übernommen:
//   Begehbar (0x636C10): nicht, wenn das untere Halbbyte von Zelle +0x1F 1 oder 2 ist oder die Flags +0x1E Bit 3
//     haben. Türzellen (Bit 2) fragen einen Auslöser der Skripte; ohne Auslöser entscheidet die Regel (hier
//     immer, weil die Skript-Auslöser noch fehlen). Gleich openheilig formats/footprints.md, Gold 0x00636C10:
//     "reject missing cells, low-nibble cell[31] classes 1/2, or cell[30] & 8; otherwise allow". Die frühere
//     Lesart mit Masken der Statics (Armalion) gilt für Gold nicht (dort zurückgezogen).
//   Gebäude einer Zelle (0x6354D0): Bodenzelle plus Versatz +0x1C/+0x1D ist die Ankerzelle, darin das erste
//     Static mit Flag 0x10. Stockwerk n: n = 0 das Gebäude, sonst sein n-tes Kind (+0x17, dann +0x1F); dessen
//     +0x2D ist der Index (ab 1) der Innenraumlage seines Sektors (0x635440, 0x634C50).
//   Zelle auf Stockwerk f für die Wegsuche (0x4F8AF0 mit 0x6354D0(cell, f)): f = 0 der Boden, sonst Stockwerk f
//     des Gebäudes dort, und der Boden, wo es keines gibt. Außerhalb des Rasters keine Zelle.
//   Standhöhe (0x636520, 0x636310): zweite Eckhöhen +0x18 mal 2,5 in Modelleinheiten, linear im Dreieck aus
//     Rautenmitte (Mittel der vier Ecken) und der Seite zur Ecke links/rechts und oben/unten des Punkts; auf
//     Stockwerk n >= 2 plus Static +0x33 mal 28.
//   Ebenenwechsel (0x5FCCB0, "Changing layers"): Halbbyte 9 Eingang (Gebäudezelle, vom Boden auf Stockwerk 1),
//     10 Ausgang (auf den Boden), 5/6/7/8 ein/zwei Stockwerke hoch/runter mit Versatz der Treppenzelle, Masse
//     (1 oder 2) auf dem Boden einer Gebäudezelle setzt auf Stockwerk 1, wo es dort begehbar ist; eine Ebene
//     außer dem Boden bleibt nur auf Gebäudezellen ("An object's layer" in docs/re/drawing.md).
#include <cstdint>
#include <map>
#include <vector>

#include "game/coords.h"
#include "game/sector_store.h"

namespace sacred::game {

struct BuildingRef {
    bool valid = false;
    int anchor_x = 0, anchor_y = 0;
    uint32_t index = 0;  // Static.PAK-Index des Gebäudes (Flag 0x10), Schlüssel für den Gebäudezustand
    uint32_t flags = 0;  // Static-Flags (0x400 offenes Gebäude)
};

// Erweiterung Paket interact: Auslöser der Skripte für Türzellen. Das Original sucht eine Zelle mit Flag-Bit 2
// (Tür) in einem Baum der Skript-Auslöser, den TriggerPatch füllt; hat sie einen, ist sie begehbar, wenn Bit 0 des
// Auslöserzustands gesetzt ist, sonst entscheidet die Regel (OpenSacred docs/re/movement.md "Which cells may be
// walked on", 0x636C10). TriggerPatch setzt das Flag auch auf Zellen ohne Tür (Truhen), deshalb fragt die Abfrage
// jede Zelle. Antwort: -1 kein Auslöser, 0 geschlossen, 1 offen.
class DoorQuery {
public:
    virtual ~DoorQuery() = default;
    virtual int door_state(int cx, int cy, int floor) const = 0;
};

// Was beim Betreten einer Zelle geschieht.
struct LevelChange {
    int floor = 0;       // neue Ebene
    int dx = 0, dy = 0;  // Versatz in Zellen (Treppen)
    bool changed = false;
    BuildingRef building;  // Gebäude der neuen Ebene (bei floor > 0)
};

class Terrain {
public:
    explicit Terrain(SectorStore& store) : store_(store) {}

    SectorStore& store() { return store_; }
    const Cell* ground(int cx, int cy);
    BuildingRef building(int cx, int cy);
    // Anzahl Stockwerke (Kinder) des Gebäudes.
    int floor_count(const BuildingRef& b);
    // Zelle des Stockwerks floor (>= 1) des Gebäudes an (cx, cy), nullptr außerhalb des Rasters oder ohne
    // dieses Stockwerk. has_floor sagt, ob es das Stockwerk gibt.
    const Cell* floor_cell(const BuildingRef& b, int floor, int cx, int cy, bool* has_floor = nullptr);
    // Zelle für die Wegsuche auf Ebene floor (siehe oben).
    const Cell* level_cell(int cx, int cy, int floor);
    bool walkable(int cx, int cy, int floor);
    // Where a walker may go. A flying one (0x4EBCA0: the Daemon under art 1094) also crosses cells of nibble 2 whose
    // lowest drawn corner is below 2 (water, chasms), whatever their flag 8; a closed trigger still stops her.
    bool passable(int cx, int cy, int floor, bool flying);
    // A spell passes (0x636A60): where one can walk, and over cells of nibble 2 (water, low obstacles), not walls (1).
    bool spell_passes(int cx, int cy, int floor);
    // Ein Reiter betritt keine Zelle der Halbbytes 3 (Teleport) und 5 bis 8 (Treppen), 0x4F7E10 (Sprungtabelle an
    // 0x4F83F0 gelesen); den Eingang (9) lässt das Pferd draußen (0x5FCCB0), hier gleich gesperrt
    // (docs/module-horses.md).
    bool mount_blocked(int cx, int cy, int floor);
    static bool cell_walkable(const Cell* c);
    // Erweiterung Paket interact: Türen und andere Zellen der Skript-Auslöser (siehe DoorQuery). nullptr: wie bisher
    // (Türen gelten als offen).
    void set_door_query(const DoorQuery* q) { doors_ = q; }
    const DoorQuery* door_query() const { return doors_; }

    // Standhöhe in Modelleinheiten an einem Punkt (Welteinheiten) auf einer Ebene.
    double stand_height(double ux, double uy, int floor);
    // Standhöhe der Zellmitte in Weltpixeln: so weit liegt, wer dort steht, im Bild über der Höhe 0. Damit rechnet
    // die Zelle unter dem Mauszeiger (0x616DCF ruft 0x636520). Nicht die gezeichnete Bodenhöhe (erste Eckhöhen):
    // auf Brücken ist die die des Flussbetts.
    double cell_stand_px(int cx, int cy, int floor);

    // Wer auf dem Boden im Mauerwerk (Halbbyte 1 oder 2) einer Gebäudezelle steht, gehört auf Stockwerk 1, wenn die
    // Zelle dort begehbar ist (0x5FCEE9 bis 0x5FCF4E: 0x6354D0 Gebäude, 0x636890 Begehbarkeit auf Stockwerk 1).
    bool belongs_upstairs(int cx, int cy);

    // Ebenenwechsel beim Betreten der Zelle (cx, cy) von Ebene floor aus. on_stairs: der Läufer kam von einer
    // Treppe (Flag 0x100 des Originals, verhindert erneutes Wechseln); wird aktualisiert.
    LevelChange enter_cell(int cx, int cy, int floor, bool& on_stairs);

private:
    struct Floors {
        std::vector<StaticObject> list;  // [0] Gebäude, [n] Stockwerk n
        int sector_x = 0, sector_y = 0;
    };
    const Floors& floors_of(const BuildingRef& b);
    static double interpolate(const int8_t h[4], double fx, double fy, double scale);

    SectorStore& store_;
    std::map<uint32_t, Floors> floors_;
    const DoorQuery* doors_ = nullptr;
};

}  // namespace sacred::game
