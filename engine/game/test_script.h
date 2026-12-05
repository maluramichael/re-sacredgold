#pragma once
// Testskript für "sacred.exe -preview game -script ...": Klicks, Befehle und Bildaufnahmen zu festen Zeitpunkten,
// damit Läufe ohne echte Maus reproduzierbar sind (Vorbild re-gruntz engine/flow/script.h, nur gelesen, eigene
// Umsetzung). Zeit ist Spielzeit; mit Skript läuft das Spiel in festen Schritten von 1/60 s.
//
// Schreibweise: Schritte mit ';' getrennt, jeder "t=<ms>:<befehl> <werte>" (ab Start) oder "+<ms>:<befehl>"
// (nach dem vorigen Schritt); ohne Zeitangabe gilt die Zeit des vorigen. Statt Leerzeichen trennt auch ','.
//   click X Y          Linksklick auf Bildpunkt (X, Y) (laufen, wie die Maus)
//   cell CX CY         Linksklick auf den Bildpunkt der Mitte der Zelle (CX, CY)
//   walk CX CY [E]     Laufbefehl zur Zelle direkt (Ebene E, ohne Angabe die erste passende)
//   hero CX CY [E]     Held auf die Zelle setzen
//   cam CX CY          Kamera auf die Zelle, Folgen aus
//   follow             Kamera folgt dem Helden
//   zoom Z             Zoom setzen
//   shot DATEI         Bild nach dem Zeichnen speichern (BMP)
//   quit               beenden
// Beispiel: -script "t=500:cell 3240 2520; +1500:shot lauf.bmp; +200:quit"
#include <cstdint>
#include <string>
#include <vector>

namespace sacred::game {

struct ScriptStep {
    enum class Kind { Click, Cell, Walk, Hero, Camera, Follow, Zoom, Shot, Quit };
    int32_t time_ms = 0;
    Kind kind = Kind::Click;
    double v[3] = {0, 0, -1};
    int count = 0;     // Anzahl Zahlen
    std::string text;  // Shot: Datei
};

// Wirft std::runtime_error mit deutscher Meldung (Schritt und Grund), wenn das Skript nicht lesbar ist.
std::vector<ScriptStep> parse_test_script(const std::string& text);

class TestScriptPlayer {
public:
    explicit TestScriptPlayer(std::vector<ScriptStep> steps) : steps_(std::move(steps)) {}
    // Schritte, die bis now_ms fällig sind (jeder genau einmal).
    std::vector<ScriptStep> due(int32_t now_ms);
    bool done() const { return next_ >= steps_.size(); }
    size_t size() const { return steps_.size(); }

private:
    std::vector<ScriptStep> steps_;
    size_t next_ = 0;
};

}  // namespace sacred::game
