#pragma once
// Tastennamen für Einstellungen und das interne Menü (ui/internal_menu.h): Windows-Tastencodes (VK_*) als Zahlen, ohne
// Windows-Header, damit Einstellungen und Tests ohne Fenster damit rechnen.
#include <string>

namespace sacred {

// Name einer Taste ("F10", "Insert", "A"); eine Taste ohne Namen in der Tabelle gibt ihre Zahl.
std::string key_name(int vk);
// Tastencode zu einem Namen (Groß- und Kleinschreibung egal) oder einer Zahl von 1 bis 254; sonst -1.
int key_code(const std::string& name);
// Tasten, die das interne Menü öffnen dürfen: F1 bis F7, F10 bis F12, Einfg, Entf, Pos1, Ende, Pause, Rollen und die
// Taste links von der 1. Frei bleiben Esc und Enter (schließen und bestätigen im Menü), die Spieltasten und F8 und F9
// (Schnellladen und Schnellspeichern im Spiel).
bool menu_key_allowed(int vk);
// Tasten für loot_key (Karte 3348, Taste zeigt alle Namen am Boden): Ctrl, Alt und die Buchstaben, die keine Spieltaste
// sind (C, F, H, I, L, M sind belegt); nie eine Taste des Menüs, nie Esc und Enter.
bool loot_key_allowed(int vk);

}  // namespace sacred
