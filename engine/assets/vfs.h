#pragma once
// Dateizugriff über mehrere Wurzeln: Mod-Ordner überlagern die Originaldaten.
//
// Reihenfolge: die Mods aus mods/load_order.txt (eine Zeile je Mod-Ordner, oberste Zeile gewinnt,
// '#' leitet Kommentare ein), danach das Spielverzeichnis. Ein Pfad wie "PAK/texture.pak" wird in
// der ersten Wurzel genommen, in der er existiert. Eigene Festlegung der Engine (das Original kennt
// keine Überlagerung, siehe openheilig formats/pak-containers.md "There is no DLC/ override").
// Ersatz einzelner Einträge in einem Archiv (Textur, Modell, Ton, Text, Tabellenzeile, Skriptfunktion) liest
// ModSet (mods/mod_set.h); das Vfs lädt es und macht es zum aktiven (das zuletzt angelegte Vfs gilt).
#include <memory>
#include <string>
#include <vector>

namespace sacred {

class ModSet;

class Vfs {
public:
    // game_dir: Spielverzeichnis mit PAK/, World/, bin/. mods_dir: Ordner mit load_order.txt (darf fehlen).
    // Lädt die Mods (mod.ini, lose Dateien, Konflikte ins Log) und setzt sie als aktive (set_active_mods).
    // original_mode: Original-Modus (-original, Einstellung original_mode, Autopilot und Schaufenster). Dann liegt
    // keine Überlagerung über den Spieldaten: kein Mod wird gelesen, das aktive ModSet ist leer (Playbook 11, 36).
    Vfs(const std::string& game_dir, const std::string& mods_dir, bool original_mode = false);

    const std::string& game_dir() const { return game_dir_; }
    // Ob dieses Vfs im Original-Modus angelegt wurde (dann ohne Mods, auch wenn ein Mods-Ordner angegeben war).
    bool original_mode() const { return original_mode_; }
    // Wurzeln in Suchreihenfolge (Mods zuerst, Spielverzeichnis zuletzt).
    const std::vector<std::string>& roots() const { return roots_; }
    // Die geladenen Mods (leer ohne load_order.txt).
    const ModSet& mods() const { return *mods_; }

    // Voller Pfad der ersten Wurzel, die rel enthält, sonst leer.
    std::string find(const std::string& rel) const;
    // Wie find, wirft mit lesbarer Meldung, wenn die Datei nirgends liegt.
    std::string require(const std::string& rel) const;
    // Alle Fundstellen von rel, wichtigste zuerst (für Archive, deren Einträge einzeln überlagert werden).
    std::vector<std::string> find_all(const std::string& rel) const;

private:
    std::string game_dir_;
    bool original_mode_ = false;
    std::vector<std::string> roots_;
    std::shared_ptr<const ModSet> mods_;
};

// Prüft, ob dir nach einem Sacred-Spielverzeichnis aussieht (PAK/texture.pak und World/sectors.wldx).
bool looks_like_game_dir(const std::string& dir);

}  // namespace sacred
