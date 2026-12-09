#pragma once
// Definitionen der Erfolge (Karte #3344, docs/module-events.md): Kennung, Text (Englisch und Deutsch), Zähler, Ziel und
// ein Feld für die Belohnung. Der eingebaute Satz ist eine Tabelle in achievement_defs.cpp; dazu kommen Dateien
// achievements.ini im Spielverzeichnis und in jedem Mod-Ordner (Vfs::find_all), die Mods oben in der Ladereihenfolge
// gewinnen: eine Kennung ersetzt die gleiche darunter, neue Kennungen kommen dazu. Ohne Fenster, ohne Sitzung.
//
// Format der Datei (eigenes einfaches Format wie sacred.ini, Zeilen "schlüssel = wert", Kommentar mit # oder ;):
//   [kennung]                 Abschnitt je Erfolg, Kennung ohne Leerzeichen
//   title = First blood       Name (Englisch); title_de = Erstes Blut (fehlt es, gilt das andere)
//   text = Defeat a creature. Beschreibung; text_de entsprechend
//   counter = kills           Zähler, siehe parse_counter
//   target = 1                Ziel (1 bis 1.000.000.000)
//   reward = gold:100         Belohnung (nur gespeichert, im Einzelspiel ohne Wirkung)
// Abschnitte ohne gültigen Zähler oder ohne gültiges Ziel und alle Zeilen, die nicht passen, werden übergangen.
#include <cstdint>
#include <string>
#include <vector>

namespace sacred {
class Vfs;
}

namespace sacred::game {

// Wovon ein Zähler zählt. Die Schreibweise in der Datei steht vor den Doppelpunkten, die Zahl dahinter (arg).
enum class CounterKind : uint8_t {
    Kills,          // kills: Kreaturen, die der Held getötet hat
    KillsBoss,      // kills_boss: davon Bosse
    KillsChampion,  // kills_champion: davon Champions
    KillsType,      // kills_type:<Typ>: Kreaturen eines Typs (Creature.pak-Kennung)
    KillsLevel,     // kills_level:<Stufe>: Kreaturen ab dieser Stufe
    HeroDeaths,     // hero_deaths: Tode des Helden
    Level,          // level: höchste erreichte Stufe
    Quests,         // quests: verschiedene erledigte Quests
    Items,          // items: aufgehobene Gegenstände
    ItemsQuality,   // items_quality:<0..15>: aufgehobene Gegenstände ab dieser Qualität
    Regions,        // regions: verschiedene betretene Regionen
    GoldGained,     // gold_gained: Summe aller Goldzuwächse
    GoldHeld,       // gold_held: höchster Goldstand
};

struct CounterSpec {
    CounterKind kind = CounterKind::Kills;
    int arg = 0;
};

// "kills", "kills_type:12" ...; false bei unbekanntem Namen, fehlender oder überflüssiger Zahl.
bool parse_counter(const std::string& text, CounterSpec* out);

struct LocalText {
    std::string en, de;
    const std::string& pick(bool german) const { return german && !de.empty() ? de : en; }
};

struct AchievementDef {
    std::string id;
    LocalText title, text;
    std::string counter;  // Schreibweise der Datei
    CounterSpec spec;
    int64_t target = 1;
    std::string reward;  // frei: gespeichert, im Einzelspiel nie angewendet
};

constexpr int64_t kMaxTarget = 1000000000;

// Der eingebaute Satz (30 Erfolge).
const std::vector<AchievementDef>& builtin_achievements();

// Liest eine Datei im Format oben; kaputte Abschnitte und Zeilen entfallen.
std::vector<AchievementDef> parse_achievement_ini(const std::string& text);

// Legt over über base: gleiche Kennung ersetzt an Ort und Stelle, neue kommen ans Ende.
void merge_achievements(std::vector<AchievementDef>& base, const std::vector<AchievementDef>& over);

// Eingebauter Satz, darüber die achievements.ini des Spielverzeichnisses, darüber die der Mods (von unten nach oben).
std::vector<AchievementDef> load_achievement_defs(const Vfs& vfs);

}  // namespace sacred::game
