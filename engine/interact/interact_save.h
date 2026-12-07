#pragma once
// Spielstand der Interaktion (Paket interact, Erweiterung zu game/savegame.h, docs/module-savegame.md): der Teil des
// Zustands, der nicht in GameSession liegt, sondern in interact::Interaction: Gegenstände am Boden (samt
// Wertesätzen), geleerte Behälter, Zustände der Auslöser und Türen mit ihren Flächen, Questbuch, Dialogsymbole und
// Teleporter. Er hängt als Abschnitt "INTR" an den Spielstand der Sitzung.
//
// Nicht gespeichert: ein offenes Dialogfenster, anstehende Gespräche und Handlungen, Meldungszeilen, die
// Gegenstandsablage ItemBag (nur ohne Inventar des Helden in Gebrauch) und der Zähler der ausgeführten Flächen.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "game/savegame.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::interact {

class Interaction;

constexpr uint32_t kInteractSaveTag = game::save_tag('I', 'N', 'T', 'R');

// Abschnitt mit dem Zustand der Interaktion (für save_session als extra).
game::SaveSection save_interaction(const Interaction& in);

// Spielstand mit Sitzung und Interaktion in einem Puffer.
std::vector<uint8_t> save_game(const game::GameSession& s, const Interaction& in);

// Lädt Sitzung und Interaktion. Der Abschnitt der Interaktion wird vor dem Zurückspielen gelesen und geprüft; bei
// einem Fehler bleiben Sitzung und Interaktion unverändert. Ein Spielstand ohne den Abschnitt lässt die Interaktion
// der frischen Sitzung stehen.
bool load_game(game::GameSession& s, Interaction& in, ByteView data, std::string* error);

// Nach einem Spielstand des Originals (game/original_load.h): Fenster, Gespräche, Handlungen und Meldungen der frisch
// geladenen Sitzung (das Fenster zum Spielbeginn) verwerfen.
void drop_pending(Interaction& in);

}  // namespace sacred::interact
