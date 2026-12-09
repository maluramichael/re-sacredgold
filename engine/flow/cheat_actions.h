#pragma once
// Was die Cheats in der Sitzung tun (flow/cheats.h, Reiter Cheats des internen Menüs ui/internal_menu.h). Alles läuft
// über Wege, die es schon gibt: Combat::set_hero_protected, set_cheat_kill, set_cheat_unseen, HeroArts::learn_all,
// Combat::script_health, Combat::add_experience, HeroCharacter::give_item. Jede Wirkung setzt die Cheat-Marke der
// Sitzung (GameSession::mark_cheated), die im Spielstand bleibt.
#include <string>

#include "flow/cheats.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::flow {

// Gerade gültigen Zustand (Schalter beim Start oder aus dem Menü) auf eine frische oder geladene Sitzung legen. Ist
// ein Cheat an, trägt die Sitzung die Marke.
void apply_cheat_state(game::GameSession& s, const Cheats& c);

// Führt einen Befehl des Menüs aus und ändert dabei c (Schalter, Tempo). Rückgabe: eine Zeile für das Menü, deutsch.
// Ein Befehl, der nicht geht (Rucksack voll, Typ unbekannt), tut nichts und setzt keine Marke.
std::string apply_cheat(game::GameSession& s, Cheats& c, const CheatCommand& cmd);

// Die Stufen des Tempos, durch die der Befehl Speed schaltet.
double next_cheat_speed(double current);

}  // namespace sacred::flow
