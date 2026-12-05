#pragma once
// Ein Skriptverzeichnis (bin/NetScript, bin/TYPE_NPC_SERAPHIM, bin/Addon/... ): Code-Dateien, Inhaltsverzeichnis
// und der DefPos-Zwischenspeicher. Das Original lädt das Verzeichnis der Heldenklasse ("Bin\NetScript%s",
// "bin\Addon\%s", OpenSacred docs/02-data-formats.md §7.2).
//
// Mods (mods/mod_set.h): load() und load_dir() übersetzen danach die Dateien netscript/<verzeichnis>/*.nsa der
// aktiven Mods (script/assembler.h) und ersetzen damit Funktionen gleichen Namens oder fügen neue an
// (set_function). Der neue Code wird hinten an FunkCode angehängt; Indizes bestehender Funktionen bleiben, so
// dass Questeinträge und Dialoge weiter auf dieselbe Funktion zeigen.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "script/defpos.h"
#include "script/vectoren.h"

namespace sacred {
class Vfs;
}

namespace sacred::script {

// Die 20 Verzeichnisse der GOG-Fassung 2.28, relativ zum Spielverzeichnis.
const std::vector<std::string>& script_directories();

class ScriptTree {
public:
    // Lädt aus einem Verzeichnis (voller Pfad). Fehlende Code-Dateien gelten als leer, Vectoren.bin muss existieren.
    static ScriptTree load_dir(const std::string& dir);
    // Lädt rel_dir (z. B. "bin/TYPE_NPC_SERAPHIM") über die Mod-Überlagerung: jede Datei aus der ersten Wurzel,
    // in der sie liegt.
    static ScriptTree load(const Vfs& vfs, const std::string& rel_dir);
    // Aus Puffern im Speicher (Tests, später Mods mit eigenem Übersetzer).
    static ScriptTree from_memory(const std::string& name, std::vector<uint8_t> funk, std::vector<uint8_t> vectoren,
                                  std::vector<uint8_t> start = {}, std::vector<uint8_t> quest = {});

    const std::string& name() const { return name_; }
    ByteView funk() const { return {funk_.data(), funk_.size()}; }
    ByteView start() const { return {start_.data(), start_.size()}; }
    ByteView quest() const { return {quest_.data(), quest_.size()}; }
    ByteView quest_pool() const { return {quest_pool_.data(), quest_pool_.size()}; }
    const Vectoren& vectoren() const { return vectoren_; }
    const DefPosFile& defpos() const { return defpos_; }
    bool has_defpos() const { return has_defpos_; }

    // Bytes eines Funktionsblocks (leer, wenn der Index nicht passt oder der Block außerhalb liegt).
    ByteView function_code(int index) const;

    // Ersetzt den Code der ersten Funktion mit diesem Namen (Groß-/Kleinschreibung egal) oder hängt eine neue
    // an. quest/region: nullptr behält die Werte (neu: -1 und 0). Rückgabe: Index; *replaced sagt, ob es die
    // Funktion schon gab. Macht vorher geholte ByteViews von funk() und function_code() ungültig.
    int set_function(const std::string& name, const std::vector<uint8_t>& code, const int32_t* quest = nullptr,
                     const int32_t* region = nullptr, bool* replaced = nullptr);

private:
    static ScriptTree load_with(const std::string& name, const std::function<std::string(const char*)>& locate);

    std::string name_;
    std::vector<uint8_t> funk_, start_, quest_, quest_pool_, vectoren_raw_, defpos_raw_;
    Vectoren vectoren_;
    DefPosFile defpos_;
    bool has_defpos_ = false;
};

}  // namespace sacred::script
