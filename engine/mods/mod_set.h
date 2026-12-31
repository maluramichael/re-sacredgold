#pragma once
// Die aktiven Mods: Ladereihenfolge, Beschreibung (mod.ini) und die losen Dateien, die einzelne Einträge der
// Archive ersetzen. Eigene Festlegung der Engine (das Original kennt keine Mods, siehe docs/mods.md).
//
// Ablauf: Vfs (assets/vfs.h) lädt beim Anlegen ein ModSet aus mods/load_order.txt und macht es zum aktiven
// (set_active_mods). Die Leser der Archive (TextureArchive, ModelPak, SoundPak, TextTable, Weapon/Creature/Items,
// ScriptTree) fragen active_mods() nach Ersatz für ihre Einträge; so bekommen alle Pakete die überlagerten
// Einträge, ohne dass sie das Vfs kennen müssen.
//
// Aufbau eines Mod-Ordners (Groß-/Kleinschreibung egal):
//   mod.ini                     Name, Version, Autor, Beschreibung, Mindestversion der Engine, script/api (Lua)
//   <script>                    Lua-Einstieg laut mod.ini (script = main.lua, api = 1), siehe game/mod_scripts.h
//   textures/<NAME>.png|.tga    ersetzt alle Einträge "<NAME>.<endung>" in texture.pak/texture03.pak
//   models/<NAME>.grn           ersetzt den Eintrag "<NAME>.GRN" in models.pak/models03.pak
//   sounds/<nummer>.wav|.mp3    ersetzt den Eintrag dieser Nummer in sound.pak
//   text/<sprache>.txt          Zeilen "name=text" bzw. "0x<kennung>=text" für global.res
//   tables/<datei>.csv          Zeilen für Items.pak, Weapon.pak, Creature.pak nach Nummer, Spalten = Feldnamen
//   netscript/<verzeichnis>/*.nsa  NetScript-Funktionen in Textform (script/assembler.h)
//   alles andere                überlagert die Datei gleichen Pfads im Spielverzeichnis (Vfs)
// Bei mehreren Mods gewinnt der in load_order.txt weiter oben stehende; jeder Konflikt steht im Log.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "re/mod_manifest.h"

namespace sacred {

// Engine-Stand für "min_engine" in mod.ini: Nummer des Meilensteins, mit dem die Mod-Schnittstelle zuletzt
// gewachsen ist (eigene Festlegung, docs/module-mods.md). 0.16: Lua-Skripte der Mods (game/mod_scripts.h).
constexpr const char* kEngineVersion = "0.16";
// Version der Lua-Schnittstelle für "api" in mod.ini (docs/module-mods.md "Lua-API"). Ein Mod mit neuerer api
// nimmt nicht teil; die Zahl wächst nur, wenn die Schnittstelle etwas verliert oder ändert, nicht bei Neuem.
constexpr const char* kLuaApiVersion = "1";

// Vergleicht Versionsnummern aus Zahlen mit Punkten ("0.15" < "0.15.1" < "1.2"), Rest nach der ersten
// Nicht-Ziffer zählt nicht. < 0, 0, > 0 wie strcmp.
int compare_versions(const std::string& a, const std::string& b);

struct ModInfo {
    std::string folder;  // Zeile aus load_order.txt
    std::string dir;     // voller Pfad
    bool has_ini = false;
    std::string name;  // aus mod.ini, sonst der Ordnername
    std::string version;
    std::string author;
    std::string description;
    std::string min_engine;
    std::string script;  // Lua-Einstieg im Mod-Ordner ("main.lua"), leer: kein Skript
    std::string api;     // Lua-Schnittstelle, für die der Mod geschrieben ist
    // Andere Mods nach Ordnername, durch Komma getrennt: needs "a>=1.2, b" (mod.ini requires), clashes "c"
    // (mod.ini incompatible).
    std::string needs;
    std::string clashes;
    // Ob das Skript laden darf (re::ScriptStatus::ApiTooNew: der ganze Mod nimmt nicht teil).
    re::ScriptStatus script_status() const { return re::script_status(script, api, kLuaApiVersion); }
};

// Warum ein Mod an requires oder incompatible scheitert.
struct ModProblem {
    std::string mod;    // Name des übergangenen Mods
    std::string other;  // verlangter Eintrag ("a>=1.2") bzw. Name des Mods, mit dem er sich nicht verträgt
    bool clash = false;
};

// Wendet requires und incompatible auf die aktiven Mods an (Reihenfolge von load_order.txt, oben gewinnt): von zwei
// unverträglichen entfällt der untere, danach alle mit fehlender oder zu alter Voraussetzung (auch Folgefälle). Eine
// Voraussetzung, die über ihrem Mod steht, rückt direkt darunter, damit der abhängige Mod sie überschreibt.
std::vector<ModProblem> resolve_dependencies(std::vector<ModInfo>& mods);

// Eine lose Datei mit dem Mod, aus dem sie stammt (Index in ModSet::mods()).
struct ModFile {
    std::string path;
    int mod = -1;
};

struct ModText {
    std::string key;   // wie in der Datei ("UI_OK", "1043", "0x1A2B3C")
    std::string text;  // UTF-8, Escapes (\n, \t, \\) aufgelöst
    int mod = -1;
};

struct ModTableCell {
    std::string column;  // wie im Kopf der CSV
    std::string value;   // Rohtext, ausgewertet vom Leser der Tabelle (gamedata/table_fields.h)
    int mod = -1;
};

struct ModTableRow {
    uint32_t id = 0;
    std::vector<ModTableCell> cells;
};

// Ein Konflikt in zerlegter Form (für Anzeigen wie den Launcher): what wie in der Logzeile ("textures/FOO",
// "text/us: UI_OK", "tables/Weapon 7901.price"), winner/loser als Index in ModSet::mods().
struct ModConflict {
    std::string what;
    int winner = -1;
    int loser = -1;
};

class ModSet {
public:
    ModSet() = default;

    // Liest mods_dir/load_order.txt, mod.ini und die Ordner aller Mods. game_dir dient nur dazu, volle Pfade von
    // Skriptverzeichnissen auf relative zurückzuführen. Meldet aktive Mods, übersprungene und Konflikte im Log.
    static std::shared_ptr<const ModSet> load(const std::string& game_dir, const std::string& mods_dir);
    // Wie load, aber mit den Zeilen einer Ladereihenfolge statt der Datei (der Launcher prüft so die noch nicht
    // gespeicherte Auswahl auf Konflikte). label steht nur im Log.
    static std::shared_ptr<const ModSet> load_lines(const std::string& game_dir, const std::string& mods_dir,
                                                    const std::vector<std::string>& lines, const std::string& label);

    bool empty() const { return mods_.empty(); }
    const std::vector<ModInfo>& mods() const { return mods_; }
    // Wurzeln der Mods in Suchreihenfolge (für Vfs), ohne das Spielverzeichnis.
    std::vector<std::string> roots() const;
    // Lesbare Zeilen, je Konflikt eine ("textures/FOO: "A" gewinnt vor "B"").
    const std::vector<std::string>& conflicts() const { return conflicts_; }
    // Dieselben Konflikte zerlegt, gleiche Reihenfolge wie conflicts().
    const std::vector<ModConflict>& conflict_list() const { return conflict_list_; }
    // Übersprungene Mods mit Grund (fehlender Ordner, zu neue Mindestversion).
    const std::vector<std::string>& skipped() const { return skipped_; }
    const std::vector<ModProblem>& problems() const { return problems_; }

    // Ersatzbild für einen Eintrag von texture.pak ("FOO.TGA", "MIX0001.444"): textures/<Name ohne Endung>.png
    // oder .tga, sonst nullptr.
    const ModFile* texture(const std::string& entry_name) const;
    // Ersatz für einen Eintrag von models.pak ("FOO.GRN" oder "FOO"), sonst nullptr.
    const ModFile* model(const std::string& entry_name) const;
    // Ersatz für Ton nummer, sonst nullptr; *mp3 sagt, ob es eine MP3-Datei ist.
    const ModFile* sound(uint32_t id, bool* mp3 = nullptr) const;
    size_t texture_count() const { return textures_.size(); }
    size_t model_count() const { return models_.size(); }
    // Alle ersetzten Tonnummern aufsteigend.
    std::vector<uint32_t> sound_ids() const;

    // Texte für eine Sprache ("us"), zusammengeführt (ein Eintrag je Schlüssel, der wichtigste Mod gewinnt).
    std::vector<ModText> texts(const std::string& language) const;
    // Zeilen einer Tabelle ("Items", "Weapon", "Creature"; Groß-/Kleinschreibung egal), aufsteigend nach Nummer,
    // je Zelle der wichtigste Mod.
    std::vector<ModTableRow> table(const std::string& name) const;
    // NetScript-Dateien für ein Skriptverzeichnis ("bin/NetScript" oder voller Pfad darunter), unwichtigster Mod
    // zuerst (spätere ersetzen frühere).
    std::vector<ModFile> script_files(const std::string& dir) const;
    // Alle Skriptverzeichnisse, für die Mods .nsa-Dateien liefern (klein, mit '/', z. B. "bin/netscript").
    std::vector<std::string> script_dirs() const;

    // Eine Zeile für Log und Anzeige: "2 Mods: 3 Texturen, 1 Modell, 0 Töne, 4 Texte, 2 Tabellenzeilen, 1 Skriptdatei".
    std::string describe() const;

private:
    void scan_mod(int index);
    // One file of a mod below textures/, models/, sounds/, text/ or tables/; shown: its path as in the mod.
    void scan_texture(int index, const std::string& shown, const std::string& full, const std::string& ext);
    void scan_model(int index, const std::string& shown, const std::string& full, const std::string& ext);
    void scan_sound(int index, const std::string& shown, const std::string& rest, const std::string& full,
                    const std::string& ext);
    void scan_text(int index, const std::string& shown, const std::string& rest, const std::string& full,
                   const std::string& ext);
    void scan_table(int index, const std::string& shown, const std::string& rest, const std::string& full,
                    const std::string& ext);
    void add_conflict(const std::string& what, int winner, int loser);

    std::string game_dir_;
    std::vector<ModInfo> mods_;
    std::vector<std::string> conflicts_, skipped_;
    std::vector<ModConflict> conflict_list_;
    std::vector<ModProblem> problems_;
    std::map<std::string, ModFile> textures_;                      // Name ohne Endung, groß
    std::map<std::string, ModFile> models_;                        // Name ohne .GRN, groß
    std::map<uint32_t, std::pair<ModFile, bool>> sounds_;          // Nummer -> Datei, MP3
    std::map<std::string, std::map<std::string, ModText>> texts_;  // Sprache klein -> Schlüssel groß -> Text
    // Tabelle klein -> Nummer -> Spalte klein -> Zelle
    std::map<std::string, std::map<uint32_t, std::map<std::string, ModTableCell>>> tables_;
    std::map<std::string, std::vector<ModFile>> scripts_;  // Verzeichnis klein mit '/' -> Dateien, wichtigster zuerst
    std::map<std::string, int> files_;  // übrige Dateien (Pfad klein) -> Mod, nur für Konfliktmeldungen
};

// Das aktive ModSet (leer, solange kein Vfs angelegt ist). Fadensicher: der Zeiger wird unter einer Sperre
// getauscht, der Inhalt ist nach dem Laden unveränderlich.
std::shared_ptr<const ModSet> active_mods();
void set_active_mods(std::shared_ptr<const ModSet> mods);

// Voller Ordner zu einer Zeile der Ladereihenfolge: volle Pfade bleiben, sonst relativ zu mods_dir.
std::string mod_folder_path(const std::string& mods_dir, const std::string& line);
// Beschreibung eines Mod-Ordners aus seiner mod.ini (ohne mod.ini: Name = letzter Teil von folder). folder ist
// die Zeile der Ladereihenfolge, dir der volle Ordner. Englische und deutsche Schlüssel wie in docs/mods.md.
ModInfo read_mod_info(const std::string& folder, const std::string& dir);

// Hilfen für die Dateiformate (auch für Tests).
// mod.ini: "schlüssel = wert" je Zeile, Abschnitte [..] und Kommentare (; #) werden übergangen, Schlüssel
// ohne Rücksicht auf Groß-/Kleinschreibung, der erste Treffer gilt, umschließende Anführungszeichen fallen weg.
std::map<std::string, std::string> parse_mod_ini(const std::string& text);
// text/<sprache>.txt: UTF-8 (BOM erlaubt), "schlüssel=text", Kommentare mit # oder ; am Zeilenanfang.
std::vector<std::pair<std::string, std::string>> parse_mod_texts(const std::string& text,
                                                                 std::vector<std::string>* errors);
// CSV mit Kopfzeile, Trennzeichen ',' oder ';' (aus der Kopfzeile erkannt), Felder in "..." mit "" als
// Anführungszeichen. Leere Zeilen und Zeilen mit # am Anfang zählen nicht.
std::vector<std::vector<std::string>> parse_csv(const std::string& text);
// Ganzzahl dezimal oder 0x-hex, mit Vorzeichen; false bei Müll.
bool parse_mod_int(const std::string& s, int64_t* out);

}  // namespace sacred
