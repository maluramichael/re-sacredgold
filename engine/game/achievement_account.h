#pragma once
// Kontoweite Datei achievements.json neben der sacred.ini (Karte #3344, docs/module-events.md): welche Erfolge
// irgendein Held dieses Rechners je erreicht hat, mit dem ersten Mal (Held, Stufe, Zeit). Der Spielstand eines Helden
// trägt seinen eigenen Stand (game/achievements.h); das Konto ist nur das Gedächtnis darüber hinaus. Geschrieben wird
// atomar (core/file.h write_file_atomic), gelesen nachsichtig: eine kaputte oder fehlende Datei ergibt ein leeres
// Konto, nie eine Ausnahme.
//
// Aufbau (eigene Festlegung, ein Wurzelobjekt):
//   { "version": 1, "unlocked": [ { "id": "first_blood", "hero": "Name", "level": 3, "time": 1765300000 } ] }
// Unbekannte Schlüssel werden übergangen und beim Schreiben nicht erhalten. Zeichen ab 0x80 stehen als \u00XX (die
// Namen der Helden sind ANSI, vermutet Latin-1), damit die Datei gültiges JSON bleibt.
#include <cstdint>
#include <string>
#include <vector>

namespace sacred::game {

struct AccountEntry {
    std::string id;
    std::string hero;
    int level = 0;
    int64_t time = 0;  // Unix-Zeit des ersten Mals, 0 unbekannt
};

struct AchievementAccount {
    std::vector<AccountEntry> unlocked;  // in der Reihenfolge des Erreichens
    bool has(const std::string& id) const;
    // false, wenn es die Kennung schon gibt (das erste Mal bleibt).
    bool add(const AccountEntry& e);
};

std::string format_account(const AchievementAccount& a);
// false bei Text, der kein JSON mit Wurzelobjekt ist; *out bleibt dann leer. Einzelne kaputte Einträge entfallen.
bool parse_account(const std::string& text, AchievementAccount* out);

// false, wenn die Datei fehlt oder nicht zu lesen ist (*out bleibt dann leer).
bool load_account(const std::string& path, AchievementAccount* out);
bool save_account(const std::string& path, const AchievementAccount& a);

// <Ordner der Ini>\achievements.json
std::string account_path(const std::string& ini_path);

}  // namespace sacred::game
