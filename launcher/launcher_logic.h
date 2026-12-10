#pragma once
// Logik des Launchers ohne Fenster (docs/launcher.md), damit sacred_test sie prüfen kann (tests/test_launcher.cpp):
// Mod-Liste aus dem Mods-Ordner und load_order.txt, Reihenfolge, Speichern, Konflikte über das ModSet der Engine,
// Mods aus .zip installieren, eigene Einstellungen (launcher.ini). Die Anzeige-Einstellungen liest und schreibt der
// Launcher mit engine/ui/settings (sacred.ini), die Spielprüfung kommt aus setup/game_check.
//
// load_order.txt, wie der Launcher sie schreibt (die Engine liest nur die Zeilen ohne '#', mods/mod_set.h):
//   # re-sacredgold load order, written by the launcher. ...
//   beispiel            aktiver Mod, oberste Zeile gewinnt
//   # anderer_mod       ausgeschalteter Mod: Kommentar aus '#' und Ordnername, nur wenn der Ordner existiert
// Ordner im Mods-Ordner, die nirgends stehen, erscheinen ausgeschaltet am Ende der Liste.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace sacred::launcher {

struct LauncherMod {
    std::string folder;  // Zeile der Ladereihenfolge: Ordnername im Mods-Ordner oder voller Pfad
    std::string dir;     // voller Ordner
    bool active = false;
    bool exists = true;  // false: steht aktiv in load_order.txt, der Ordner fehlt
    bool has_ini = false;
    std::string name;  // aus mod.ini (UTF-8), sonst der Ordnername
    std::string version;
    std::string author;
    std::string description;
    std::string min_engine;
    std::string script;  // Lua-Einstieg aus mod.ini, leer: reiner Datenmod
    std::string api;     // Lua-Schnittstelle, für die der Mod geschrieben ist
    // min_engine größer als die Engine (kEngineVersion) oder api neuer als die Lua-Schnittstelle (kLuaApiVersion): die
    // Engine überspringt den Mod.
    bool too_new() const;
    // Nur die Lua-Schnittstelle: script mit zu neuer api.
    bool api_too_new() const;
    // Kurzer Text, warum das Skript nicht laden würde (zu neue api, api fehlt, ...); leer, wenn alles stimmt.
    std::string script_problem() const;
};

// Mods, die die Engine wegen requires oder incompatible übergeht, je eine Zeile für das Fenster.
std::vector<std::string> dependency_problems(const std::string& game_dir, const std::string& mods_dir,
                                             const std::vector<LauncherMod>& mods);

// Liest load_order.txt (aktive und ausgeschaltete Zeilen in ihrer Reihenfolge) und hängt die übrigen Unterordner
// des Mods-Ordners ausgeschaltet an (nach Namen sortiert, ohne Ordner mit '.' am Anfang). Doppelte Zeilen zählen
// einmal. Ein fehlender Mods-Ordner ergibt eine leere Liste.
std::vector<LauncherMod> scan_mods(const std::string& mods_dir);

// Text von load_order.txt in der Form oben.
std::string format_load_order(const std::vector<LauncherMod>& mods);
// Schreibt mods_dir/load_order.txt (legt den Ordner an). false mit *error, wenn das nicht geht.
bool save_load_order(const std::string& mods_dir, const std::vector<LauncherMod>& mods, std::string* error);

// Verschiebt den Eintrag index um delta Plätze (-1 hoch, +1 runter). Neuer Index, oder index, wenn es nicht geht.
size_t move_mod(std::vector<LauncherMod>& mods, size_t index, int delta);

// Ein Konflikt zwischen aktiven Mods: what wie im Log der Engine ("textures/UI_MAIN_SKY", "text/us: 1043",
// "tables/weapon 7901.price", "netscript bin/netscript: Name"), winner/loser als Namen der Mods.
struct LauncherConflict {
    std::string what;
    std::string winner;
    std::string loser;
};

// Konflikte der aktiven, vorhandenen Mods in der gegebenen Reihenfolge: lädt sie wie die Engine über
// ModSet::load_lines (Texturen, Modelle, Töne, Texte, Tabellenzellen, Dateien) und übersetzt die NetScript-Dateien
// mit dem Assembler der Engine, um gleichnamige Funktionen zu finden (wie script/script_tree.cpp beim Laden).
std::vector<LauncherConflict> find_conflicts(const std::string& game_dir, const std::string& mods_dir,
                                             const std::vector<LauncherMod>& mods);

struct InstallResult {
    bool ok = false;
    bool exists = false;  // Zielordner gibt es schon (und overwrite war false)
    std::string folder;   // Ordnername im Mods-Ordner
    size_t files = 0;
    std::string error;
};

// Installiert einen Mod aus einer .zip in den Mods-Ordner. Liegen alle Dateien unter einem gemeinsamen Ordner,
// wird dieser der Mod-Ordner, sonst der Name der .zip ohne Endung. Jeder Eintragsname wird mit safe_zip_path
// geprüft; ein einziger unsicherer Name (.., absolut, Laufwerk) lehnt das ganze Archiv ab, bevor etwas geschrieben
// wird. Alle Einträge werden vor dem Schreiben einmal ganz entpackt und per CRC-32 geprüft. Verknüpfungen und
// "__MACOSX/" werden übergangen. overwrite: vorhandene Dateien im Zielordner werden ersetzt, andere bleiben.
InstallResult install_mod_zip(const std::string& zip_path, const std::string& mods_dir, bool overwrite);

// Nimmt einen frisch installierten Ordner in die Liste auf: aktiv, hinter dem letzten aktiven Mod (vorhandene Mods
// behalten ihren Vorrang). Steht er schon in der Liste, wird er nur eingeschaltet und neu gelesen. Index des Eintrags.
size_t add_installed(std::vector<LauncherMod>& mods, const std::string& mods_dir, const std::string& folder);

// Eine Stelle zum Anspielen frisch gebauter Dinge (try.txt neben dem Launcher, im Repository tools/try.txt).
struct TryPreset {
    std::string name, label, args, script;
};
// Zeilen "name|Beschreibung|Schalter|Eingaben", '#' leitet Kommentare ein.
std::vector<TryPreset> parse_try_list(const std::string& text);
// Schalter für die Engine: ohne Menü und Intro ins Spiel, Film und Hilfefenster wegdrücken, Maus und Tasten bleiben.
std::string try_arguments(const TryPreset& p);

// Einstellungen des Launchers selbst (launcher.ini neben dem Launcher), "schlüssel = wert" wie mod.ini.
struct LauncherConfig {
    std::string game_dir;       // leer: Vorgabe (Apps-Eintrag SacredDir, GOG-Registry, Ordner der Exe)
    bool close_on_play = true;  // Launcher schließt, wenn das Spiel startet
    std::string args;           // zusätzliche Argumente für die Engine ("More switches")
    std::string mods_dir;       // leer: "mods" neben dem Launcher
    std::map<std::string, std::string> switches;  // Entwickler-Schalter ("-load" -> "3"), Zeilen "switch.load = 3"
};
LauncherConfig parse_launcher_config(const std::string& text);
std::string format_launcher_config(const LauncherConfig& c);
bool load_launcher_config(const std::string& path, LauncherConfig* out);
bool save_launcher_config(const std::string& path, const LauncherConfig& c);

// "1920x1080", "1920 x 1080" oder "1920*1080"; Grenzen wie sacred.ini (320x240 bis 16384x16384).
bool parse_resolution(const std::string& text, int* width, int* height);

// Kommandozeile für die Engine: -data "<spiel>" -mods "<mods>" [extra]. Backslash vor dem schließenden
// Anführungszeichen wird vermieden (würde es maskieren).
std::string engine_arguments(const std::string& game_dir, const std::string& mods_dir, const std::string& extra);

}  // namespace sacred::launcher
