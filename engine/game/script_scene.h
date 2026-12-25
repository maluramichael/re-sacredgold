#pragma once
// Zustand der Szenenbefehle des Skript-Hosts (docs/module-script.md "Verhalten, Animation, Ton und Szene"):
// Anim- und Kinomodus (88, 89, 134), Warteschlangen der Kreaturen, Blickpunkt (70) und die Aufträge, die nur die
// Anwendung ausführen kann (99, 121). Ohne Windows-Header.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sacred::game {

// Ein Eintrag in der Warteschlange einer Kreatur (Vektor +0x588, die Arten wie dort).
struct SceneStep {
    enum class Kind : uint8_t {
        Walk = 1,
        Wait = 2,
        Clip = 3,
        ActObj = 6,
        Teleport = 9,
        Morph = 10,
        Object = 11,
        Call = 12,
        Sound = 14
    };
    Kind kind = Kind::Walk;
    int32_t value = 0;    // Wait: Bedingung 0x58..0x5F, Clip: Platz, Morph/Object: Typ, ActObj: 1 öffnen, Call: Quest
    uint32_t other = 0;   // Wait: die andere Kreatur, 0 der Held; Object: 1 with a world point; Call: caller
    double x = 0, y = 0;  // Walk, Teleport: Ziel in Welteinheiten; Wait 5F: x Frist auf SceneState::time
    int floor = 0;
    int tries = 0;  // Walk: Befehle ohne Fortschritt
    double from_x = 0, from_y = 0;
    std::string text;  // ActObj, Object: Objekt, Sound: Name, Call: Funktion
};

struct SceneState {
    bool anim = false;    // Bit 1 des Moduswortes: Datensätze mit Kreatur warten in deren Schlange
    bool cinema = false;  // Bit 2: Balken, keine Maus in der Welt
    uint32_t focus = 0;   // Kreatur der Kamera (SetFocus), 0 der Held
    double time = 0;      // Uhr der Wartezeiten (Sekunden)
    std::map<uint32_t, std::vector<SceneStep>> queues;  // je Kreaturkennung
};

// Partikel (99, 0x4A8BB0): Namen (01) und bis zu fünf Zahlen (0B) wie im Datensatz. Gezeichnet wird in
// scene/particles.h (#3713).
struct ParticleRequest {
    std::string name, second;
    int32_t n[5] = {-1, -1, -1, 0, 0};  // Zelle x, y, Farbe 0x00RRGGBB, Variante, Stockwerk
    int count = 0;                      // wie viele Zahlen der Datensatz hat (die Form der Statuen hat zwei)
    bool statue = false;                // Kraftquelle der Statuen (0x4A9502): Funken der Variante 2 am Helden
};

// AutoSave (121, 0x4AC740): Name des Spielstands als Textschlüssel (1E) oder Textnummer (1D).
struct AutoSaveRequest {
    int32_t number = 0;
    std::string key;
};

}  // namespace sacred::game
