#pragma once
// Gegenstände zwischen dem Rucksack eines Helden und der gemeinsamen Truhe (game/shared_chest.h) verschieben, ohne
// dass ein Absturz zwischen den Schritten einen Gegenstand verliert (Karte 3349; Quelle kirides/sacred-bild Issue 9:
// die Entnahme muss atomar sein). Ohne Fenster und ohne Platte: die zwei Schreibvorgänge kommen als Funktionen herein,
// damit die Tests nach jedem Schritt abbrechen können (tests/test_shared_chest.cpp).
//
// Reihenfolge (eigene Festlegung, Begründung in docs/module-savegame.md "Gemeinsame Truhe"). Verlust ist für ein
// Einzelspiel schlimmer als Verdoppelung, deshalb schreibt zuerst, wer den Gegenstand aufnimmt, dann, wer ihn abgibt:
//   Einlegen:
//     1 Truhendatei mit dem Gegenstand schreiben, 2 aus dem Rucksack nehmen, 3 Spielstand des Helden schreiben.
//   Entnehmen:
//     1 in den Rucksack legen, 2 Spielstand des Helden schreiben, 3 Truhendatei ohne den Gegenstand schreiben.
// Ein Abbruch nach Schritt 1 (Einlegen) oder nach Schritt 2 (Entnehmen) lässt den Gegenstand auf der Platte zweimal
// zurück, in der Truhe und im Stand des Helden; nie null Mal. Scheitert ein Schritt ohne Absturz, wird zurückgenommen,
// was sich ohne neues Schreiben zurücknehmen lässt (Einlegen Schritt 1, Entnehmen Schritt 2).
#include <cstdint>
#include <functional>

#include "game/hero_inventory.h"
#include "game/shared_chest.h"

namespace sacred::game {

// Die zwei Schreibvorgänge. Beide geben true zurück, wenn die Datei steht. save_hero schreibt den Spielstand der
// laufenden Sitzung (app/shared_chest_play.cpp); write_chest die Datei der Truhe (SharedChest::save).
struct ChestIo {
    std::function<bool(SharedChest&)> write_chest;
    std::function<bool()> save_hero;
};

enum class ChestMove : uint8_t {
    Ok,
    NotFound,         // den Gegenstand gibt es nicht (oder liegt nicht im Rucksack, nicht am Zeiger)
    NoRoom,           // kein Platz in der Truhe bzw. im Rucksack
    ChestNotWritten,  // die Truhendatei ließ sich nicht schreiben (Einlegen: nichts geändert)
    HeroNotSaved      // der Spielstand ließ sich nicht schreiben (Entnehmen: nichts geändert)
};
const char* chest_move_name(ChestMove r);

// Einlegen: der Gegenstand liegt im Rucksack oder am Zeiger. Nach Ok ist er weg und in der Truhe. Wird nur der
// Spielstand nicht geschrieben, ist er schon weg: HeroNotSaved, der Held soll von Hand speichern (bis dahin steht er
// im alten Stand noch im Rucksack, also doppelt, aber nicht verloren).
ChestMove chest_deposit(HeroInventory& inv, SharedChest& chest, uint32_t item_id, const ChestIo& io);
// Entnehmen: die Seriennummer der Truhe. Bei ChestNotWritten liegt der Gegenstand schon im Rucksack und im
// gespeicherten Stand; die Truhe merkt sich die Änderung (dirty) und schreibt beim nächsten Vorgang erneut.
ChestMove chest_withdraw(HeroInventory& inv, SharedChest& chest, uint32_t serial, const ChestIo& io);

}  // namespace sacred::game
