#pragma once
// Lua-Skripte der aktiven Mods (HANDBUCH.md Abschnitt 36, docs/module-mods.md "Lua-API"). Je Mod mit "script" und
// passender "api" in der mod.ini eine eigene Lua-Maschine (re::LuaHost aus engine/lua_host): abgeschottet, mit Grenzen
// für Befehle und Speicher, mit dem Zufall der Engine statt math.random. Ein Mod, der einen Fehler wirft oder eine
// Grenze verletzt, wird gestoppt und im Log gemeldet; die anderen und das Spiel laufen weiter.
//
// Ereignisse (Mods melden sich mit engine.register_handler(name, fn) an):
//   on_game_start()    Die Sitzung beginnt (neues Spiel oder geladener Spielstand, Welt ist da).
//   on_frame(dt)       Jedes Spielbild, solange das Spiel läuft (nicht im Menü, nicht bei angehaltenem Spiel); dt in
//                      Sekunden Bildzeit wie bei der Spiellogik (flow::frame_dt: gemessen, höchstens 0,1 s, im
//                      Testskript fest 1/60 s). Die Folge der Aufrufe hängt also von der Bildrate ab.
// Mods laufen in umgekehrter Ladereihenfolge (der unterste zuerst, der oberste zuletzt), damit der Mod, der bei Daten
// gewinnt, auch bei den Ereignissen das letzte Wort hat.
//
// Im Original-Modus (-original, Autopilot) wird nichts geladen. Mods bekommen keinen Zugriff auf Speicheradressen
// oder Dateien; sie sehen nur, was die Engine ausdrücklich anbietet (bis jetzt nichts außer den Ereignissen).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mods/mod_set.h"
#include "re/lua_host.h"

namespace sacred {

constexpr const char* kModEvents[] = {"on_game_start", "on_frame"};

class ModScripts {
public:
    // Lädt die Skripte aller Mods in mods. seed: Startwert der Zufallsfolgen (je Mod eine eigene, aus seed
    // abgeleitet: gleiche Sitzung, gleiche Mods, gleiche Zahlen).
    static std::unique_ptr<ModScripts> load(const ModSet& mods, uint32_t seed);
    ~ModScripts();
    ModScripts(const ModScripts&) = delete;
    ModScripts& operator=(const ModScripts&) = delete;

    void game_start();
    void frame(double dt);
    // Allgemein: ruft das Ereignis bei allen laufenden Mods auf; Anzahl der aufgerufenen Handler.
    size_t emit(const std::string& event, const std::vector<re::LuaValue>& args);

    size_t running() const;  // Mods mit Skript, die noch laufen
    size_t stopped() const;  // Mods mit Skript, die gestoppt wurden oder gar nicht erst geladen werden konnten
    // Meldungen (Fehler, Grenzen, nicht ladbare Skripte), eine je Zeile, auch im Log.
    const std::vector<std::string>& messages() const { return messages_; }
    // Ausgaben der Mods (print, engine.log), eine je Zeile, auch im Log.
    const std::vector<std::string>& output() const { return output_; }

private:
    ModScripts() = default;
    struct Script;
    std::vector<std::unique_ptr<Script>> scripts_;
    std::vector<std::string> messages_, output_;
    size_t failed_to_load_ = 0;  // Mods mit Skript, für die keine Maschine entstand (falsche api, Datei fehlt)
};

}  // namespace sacred
