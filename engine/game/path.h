#pragma once
// Wegsuche über das Zellraster mit Ebenen (Boden und Stockwerke). Ohne Windows-Header.
//
// Nach OpenSacred docs/re/movement.md "The way" (0x4FABE0, 0x4F8AF0, 0x4FCC80), dort "confirmed by code":
//   - Fenster von 55 x 55 Zellen um den Läufer; ein Ziel weiter als 25 Zellen auf einer Achse wird zuerst
//     entlang der Linie herangeholt: d = gerundete Wurzel des Abstandsquadrats + 1, getestet werden die Zellen
//     start + floor(span * k / d) für k = 27 bis 2, die erste begehbare ist das Teilziel (sonst k = 2).
//   - Zuerst die gerade Linie Zelle für Zelle (Schritt entlang der längeren Achse, entlang der kürzeren, wo der
//     Fehler überläuft, bei einem Schrägschritt auch die beiden Eckzellen); ist sie frei, ist der Weg gerade.
//   - Sonst die Suche im Fenster mit Ebenen (Stockwerksnummern); jede Zelle muss auf der Ebene des Läufers
//     begehbar sein, Ebenen wechseln an Eingängen, Ausgängen und Treppen (Terrain::enter_cell).
// Eigene Festlegung statt des Originals: die Suche ist A* mit acht Nachbarn (Schrägschritt nur, wenn beide
// Eckzellen begehbar sind, Kosten 10 und 14, Schätzung oktil). Das Original sucht mit vier Nachbarn in Generationen
// nach Kosten 1/3/6 und macht aus L-Ecken Schrägschritte; der Weg ist ähnlich, aber nicht zellgleich.
// Ohne Weg: Teilweg zur erreichten Zelle, die dem Ziel am nächsten liegt (das Original geht bis zu 15 Zellen
// entlang der Linie und sucht zur letzten freien, docs/re/movement.md "With no way").
#include <vector>

#include "game/coords.h"

namespace sacred::game {

class Terrain;

struct PathOptions {
    int window = 55;      // Kantenlänge des Suchfensters in Zellen (0x1B je Seite)
    int far_limit = 25;   // weiter entfernte Ziele werden entlang der Linie herangeholt
    int max_floors = 4;   // Ebenen 0..3 (8 im Original, Gold hat höchstens 4 Stockwerke)
    bool try_straight = true;
};

struct Path {
    bool found = false;     // Ziel (oder Teilziel) erreicht
    bool partial = false;   // nur bis in die Nähe
    bool straight = false;  // gerade Linie
    bool leg = false;       // Ziel war zu weit, Teilziel entlang der Linie
    CellPos goal;           // tatsächlich angesteuerte Zelle
    std::vector<CellPos> cells;  // ab dem Nachbarn des Starts bis zum Ziel, mit Ebene nach dem Betreten
    int expanded = 0;       // untersuchte Knoten (für Tests und Messung)
};

// goal.floor < 0: jede Ebene gilt.
Path find_path(Terrain& t, const CellPos& start, const CellPos& goal, const PathOptions& opt = {});

// Gerade Linie wie oben; true, wenn frei. cells bekommt die Zellen ab dem Nachbarn des Starts.
bool straight_line(Terrain& t, const CellPos& start, const CellPos& goal, std::vector<CellPos>* cells);

}  // namespace sacred::game
