#pragma once
// Karte des Helden (docs/module-hud.md "Karten"): was aufgedeckt ist, welche Sektoren er betreten hat und die Nadel
// der Weltkarte. Reiner Zustand ohne Zeichnen; gezeichnet wird in engine/hud (map_view.h). Die Marken der Skripte
// (SetMapIcon) führt der Skript-Host (script_items.h).
//
// Aufgedeckt (selbst gelesen): je Sektor 128 Byte ab +0x180, ein Bit je 2 x 2 Zellen, Byte (dy / 2) * 4 + dx / 16,
// Bit (dx / 2) & 7 (0x622B10 setzt, 0x622C80 liest); der Spielstand des Originals führt die 128 Byte hinter den Flags
// des Sektors (0x623240). Um den Helden wird bei jedem Zellenwechsel eine Maske gestempelt (0x5997C0): bei Tag 29 x 29
// (0x8915CC), bei Nacht 15 x 15 (0x891328), im Verlies 15 x 15 (0x891409). Welche Maske wann gilt (Nacht von 22:20 bis
// 03:20, Verlies vor Uhrzeit), folgt OpenSacred docs/re/maps.md, hier nicht gelesen.
#include <array>
#include <cstdint>
#include <map>

namespace sacred::game {

class SaveReader;
class SaveWriter;

enum class StampKind : uint8_t { Day, Night, Dungeon };

class ExploredMap {
public:
    using Bits = std::array<uint8_t, 128>;
    struct Sector {
        Bits bits{};
        bool entered = false;  // Flag 0x20000 (0x1000) des Originals: der Held war darin
    };

    // Der Held steht auf der Zelle: bei einem Zellenwechsel Maske stempeln und den Sektor merken.
    void visit(int cx, int cy, StampKind kind);
    void stamp(int cx, int cy, StampKind kind);
    void set_explored(int cx, int cy);
    bool explored(int cx, int cy) const;

    void enter(int sx, int sy);
    bool entered(int sx, int sy) const;
    // Gesehen (Flag 0x400, 0x6263B0): betreten oder neben einem betretenen Sektor.
    bool seen(int sx, int sy) const;

    const Sector* sector(int sx, int sy) const;
    const std::map<int, Sector>& sectors() const { return sectors_; }  // Schlüssel sy * 100 + sx
    void set_sector(int sx, int sy, const Sector& s);
    void clear_sectors();  // die Nadel bleibt
    // Wächst bei jeder Änderung der Bits (Anzeige legt ihre Texturen dann neu an).
    uint32_t revision() const { return revision_; }

    // Nadel der Weltkarte (Kompassmarke 2, +0x7674, 0x4A63B0), in Welteinheiten.
    bool has_pin() const { return has_pin_; }
    double pin_x() const { return pin_x_; }
    double pin_y() const { return pin_y_; }
    void set_pin(double x, double y) { has_pin_ = true, pin_x_ = x, pin_y_ = y; }
    void clear_pin() { has_pin_ = false; }

    // Spielstand der Engine (savegame.cpp, Abschnitt "MAPS").
    void save(SaveWriter& w) const;
    static ExploredMap load(SaveReader& r);

private:
    std::map<int, Sector> sectors_;
    bool has_pin_ = false;
    double pin_x_ = 0, pin_y_ = 0;
    int last_x_ = -1, last_y_ = -1;
    uint32_t revision_ = 1;
};

}  // namespace sacred::game
