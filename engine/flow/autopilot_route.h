#pragma once
// Route files of the autopilot (tests/playthrough/NN_name.route, docs/durchspielen.md): their steps and how to read
// them.
//
// Befehle der Route (eine je Zeile, '#' Kommentar), mehr kann sie nicht:
//   step S<n> [Text]        Schritt aus docs/plan.md für Anzeige und Fortschritt
//   limit <s>               Zeitgrenze des Abschnitts (Ablaufzeit in Sekunden, Vorgabe 300)
//   await <Zustand> [skip]  warten auf logos, menu, loading, movie, game, gamemenu; skip: Filme mit Esc überspringen;
//                           "await movie" also counts a film that began in the step before
//   click <Ziel>            Linksklick auf ein Ziel der Oberfläche (app/game_shell.cpp locate)
//   hero <n>                Linksklick auf Figur n der Heldenwahl; "hero class": die Figur der gewählten Klasse
//                           (-autopilot-class)
//   key <Taste>             esc, enter, space, i, c
//   type <Text>             Text tippen
//   answer <n>              Knopf n des offenen Fensters anklicken
//   close                   alle Fenster mit ihrem ersten Knopf schließen
//   talk <Name>             zur Kreatur des Namens gehen und sie anklicken, bis ihr Fenster offen ist
//   touch <name>            walk up to the creature and click it once, without waiting for a window; a container with
//                           that name (the pump switch of the dam): click it until it is open
//   open <cx> <cy>          den Behälter in der Zelle anklicken, bis er geleert ist
//   walk <cx> <cy> [r]      auf den Boden klicken, bis der Held höchstens r Zellen entfernt ist (Vorgabe 1)
//   march <cx> <cy> [r]     weit entferntes Ziel: Weg über die ganze Karte planen (flow/autopilot_march.h) und ihn
//   march <Name> [r]        wie "walk" abklicken, bis r Zellen vor der Zelle bzw. der Figur (Vorgabe 3 bzw. 4)
//   march <Name> <r> floor  dasselbe, aber auch auf dem Stockwerk der Figur (Treppen, Obergeschoss)
//   gate <cx> <cy> <zx> <zy>  auf die Zelle eines Tors klicken, bis der Held bei der Zielstelle steht oder (Teleport)
//                           mit einem Sprung um mehr als 30 Zellen woanders ankommt
//                           The cell itself counts, not the one next to it: a trigger area can be a single cell
//   gate <Name> <zx> <zy>   dasselbe für ein benanntes Objekt (Teleporter eines Skripts)
//   hunt <cx> <cy> <r>      hingehen und jede angreifbare Kreatur bis r Zellen um die Stelle bekämpfen
//   hunt <cx> <cy> <r> <Name>  also the named one, wherever it is (a leader whose death has a consequence): the step
//                              ends with its death, or the run stops here
//   hunt <cx> <cy> <r> !<Name>  all but the named one
//   loot <r>                liegende Gegenstände bis r Zellen um den Helden anklicken
//                           a thing whose pickup runs a script and that no click reaches: he walks up to it
//   equip                   Inventar öffnen und einen Gegenstand aus dem Rucksack anlegen (schließen: key i)
//   buy <n> [cx cy [cx cy]] sell the loot to the merchant (nearest to the cell) and buy healing potions until n are in
//                           the backpack; does without when he cannot be reached. Two merchants close together: he
//                           goes to and fro between them, each visit finds a new shelf
//   wait <s>                nichts tun
//   shot <Name>             Bild der Wegmarke speichern
//   protect on|off          Unverwundbarkeit (die einzige Hilfe, gezählt)
//   wary on|off             "march" goes round the enemies it sees and plans again in every sector
//   remember / compare      Zustand merken bzw. mit dem gemerkten vergleichen (Prüfung von Speichern und Laden)
//   expect quest <n> open|done
//   expect kills <n>        Tötungen in dieser Sitzung
//   expect clear <cx> <cy> <r>   keine angreifbare Kreatur mehr um die Stelle
//   gap <Text>              ab hier ist ein Scheitern der bekannte Fehler der Engine (Ende mit Code 3); läuft der
//                           Abschnitt doch durch, endet der Lauf mit Code 4, damit die Zeile entfernt wird
#include <string>
#include <vector>

namespace sacred::flow {

struct RouteStep {
    int line = 0;
    std::string verb;
    std::vector<std::string> args;
    std::string text() const;  // die Zeile, wie sie in der Route steht
};
struct RouteSection {
    std::string name;  // Dateiname ohne .route
    std::vector<RouteStep> steps;
};

// Wirft std::runtime_error (Abschnitt, Zeile, Grund) bei unbekanntem Befehl oder falscher Zahl der Werte.
RouteSection parse_route(const std::string& name, const std::string& text);

}  // namespace sacred::flow
