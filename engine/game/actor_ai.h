#pragma once
// Kreaturen ohne Gegner in der Nähe (Meilenstein 8, erster Teil): Wachen und Schlafen, Umherlaufen und Stehen
// nach dem Flagwort, Laufbefehle der Skripte. Kein Kampf (das baut das Paket rules). Ohne Windows-Header.
//
// Nach OpenSacred docs/re/ai.md (dort am Code der GOG-Exe gelesen, hier übernommen, nicht selbst geprüft):
//   "The world's tick": Entscheidungen fallen auf einem Takt der Welt von 0,1 s, Bewegung und Bewegungsbilder
//     laufen in jedem Bild.
//   "Dormant and awake": wach ist eine Kreatur bis 1.500 Einheiten entlang der Rasterachse x und 1.000 entlang y
//     vom Helden; der Held sieht sich alle 0,3 s um (0x547070).
//   "The idle action" (0x54EA30): eine stehende feindliche Kreatur 800 bis 1.875 vom Helden macht bei jedem
//     Umsehen in einem von zehn Fällen eine Geste (hier: keine), sonst in einem von vier einen Schritt: Kreaturen
//     des Startskripts und der Init-Funktionen zu einem Punkt bis 150 um sich (in einem von vier Fällen nach
//     Hause), Kreaturen der Enter-Funktionen auf ihren um -30 bis +30 Grad um den Helden gedrehten Ort (die
//     Heimat zieht mit).
//   "The peaceful creatures' behaviours" (0x4EF150, je Takt): Wildtiere (0x40, 0x80) fliehen im Lauf vor dem
//     Helden unter 300 (je Achse weg um die halbe bis doppelte Entfernung, quer um bis zur halben), gehen über
//     380 von zu Hause zurück bis 50 heran, sonst mit Chance 1/101 zu einem Punkt bis 100 um zu Hause;
//     Nutztiere (0x10, 0x20) treten unter 200 auf den Spiegelpunkt 2 * selbst - Held, sonst 1/101 bis 150 um zu
//     Hause; Wachen (0x4000) schlendern mit 1/101 bis 200 um ihren Posten, über 90 vom Posten gehen sie zurück;
//     0x800 und 0x1000 stehen; Kategorie 0x20 (Typen 163 bis 166) bewegt sich nie; eine Kreatur mit Dialog
//     steht still.
//   Flagwort einer Enter-Kreatur ohne Marken beim ersten Takt: feindlich 1, Klasse 6 0x20, Gaukler 0x10000000,
//     sonst 8 (Bürger). Kreaturen des Startskripts und der Init-Funktionen ohne Marken stehen.
// Vereinfacht (vermutet, eigene Festlegung): das Verhalten der Bürger (8, 0x400) ist hier ein Schlendern wie das
// der Wachen um die Heimat (bis 200, Chance 1/101, über 400 zurück); Gesten, Gruppenschritte, Partner, Häuser,
// Tageszeiten, Ausweichen und Gedränge fehlen. Wege sind gerade Linien über begehbare Zellen in geladenen
// Sektoren; ist die Linie versperrt, bleibt die Kreatur stehen. Skriptwege (NPC_Goto) und die Verfolgung suchen.
// Ein Skriptweg wird unterwegs wieder gesucht: alle 2,5 s und nach dem ersten Punkt eines gesuchten Wegs (0x4F4770).
// Jede betretene Zelle wechselt die Ebene wie beim Helden (0x5FCCB0), und eine Zelle, die den Schritt abweist,
// beendet den Gang (0x593CE0).
#include <cstdint>

#include "game/actors.h"

namespace sacred::game {

class Terrain;

struct BrainStats {
    uint64_t ticks = 0;
    uint64_t decisions = 0;  // wache Kreaturen je Takt, summiert
    uint64_t walks = 0;      // begonnene Wege
    uint64_t blocked = 0;    // verworfene Wege (Linie versperrt oder Sektor nicht geladen)
    uint64_t flights = 0;    // Fluchten der Wildtiere
};

class CreatureBrain {
public:
    CreatureBrain(Terrain& terrain, ActorTypes& types, uint32_t seed = 1);

    // Ein Bild: Bewegung aller laufenden Kreaturen, alle 0,1 s die Entscheidungen der wachen.
    void update(Population& pop, const Hero& hero, double dt);
    // Laufbefehl zu einem Punkt (Welteinheiten). false, wenn kein gerader Weg frei ist; mit search wird dann
    // ein Weg gesucht wie beim Helden (path.h).
    // floor: Zielebene, -1 jede (die Suche der Exe nimmt dann die der Kreatur).
    bool order_walk(Creature& c, double ux, double uy, Stride stride, bool search = false, int floor = -1);
    // Skriptweg (NPC_Goto) zum Ziel goto_x/goto_y auf Ebene goto_floor suchen, immer mit der Suche der Exe; ein
    // Teilweg wird zum Ziel (0x4FB710). straight wie PathOptions::try_straight.
    bool script_walk(Creature& c, bool straight);
    // Original-Modus: gesuchte Wege mit der Suche der Exe (path.h PathOptions::exe_search).
    void set_exe_search(bool on) { exe_search_ = on; }
    // Mehrspieler (Host): Orte der Helden der Spieler. Kreaturen nah bei einem von ihnen sind wach, auch wenn der
    // eigene Held weit weg steht (sonst stünden die Feinde um einen fernen Spieler still).
    void set_extra_awake(std::vector<std::pair<double, double>> points) { extra_awake_ = std::move(points); }
    // Sofort an einen Ort setzen (Teleport).
    void place(Creature& c, double ux, double uy, int floor);
    // Stockwerk einer Kreatur, die neu an eine Stelle gekommen ist: vom Mauerwerk eines Gebäudes auf dessen
    // Stockwerk 1 (Terrain::belongs_upstairs). Einmal je Creature::settled, erst bei geladenem Sektor.
    void settle(Creature& c);

    const BrainStats& stats() const { return stats_; }
    // Spielstand (savegame.h): Zufallszustand und die beiden Takte.
    struct Snapshot {
        uint32_t seed = 1;
        double tick_acc = 0, look_acc = 0;
    };
    Snapshot snapshot() const { return {seed_, tick_acc_, look_acc_}; }
    void restore(const Snapshot& s) {
        seed_ = s.seed;
        tick_acc_ = s.tick_acc;
        look_acc_ = s.look_acc;
    }
    uint32_t random() {
        seed_ = seed_ * 214013u + 2531011u;  // wie rand() der C-Bibliothek
        return (seed_ >> 16) & 0x7FFF;
    }

private:
    void move(Creature& c, double dt);
    void decide(Creature& c, const Hero& hero, bool look);
    // Gefolge (docs/module-game.md "Gefolge").
    void follow(Creature& c, const Hero& hero, bool danger);
    void put_near(Creature& c, const Hero& hero);
    void step_off(Creature& c, const Hero& hero, Stride gait);
    bool sector_loaded(double ux, double uy) const;
    double rnd_range(double lo, double hi);

    Terrain& terrain_;
    ActorTypes& types_;
    uint32_t seed_;
    bool exe_search_ = false;
    std::vector<std::pair<double, double>> extra_awake_;
    double tick_acc_ = 0, look_acc_ = 0;
    BrainStats stats_;
};

}  // namespace sacred::game
