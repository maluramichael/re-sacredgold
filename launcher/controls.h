#pragma once
// Welche Einstellung der sacred.ini und welcher Startschalter der Engine in welchem Bedienelement des Launchers
// steckt (docs/launcher.md). Das Fenster (main.cpp) arbeitet nur diese Tabellen ab; tests/test_launcher.cpp liest
// die Schalter aus app/*.cpp und die Schlüssel aus ui/settings und wird rot, wenn hier einer fehlt.
// Zwei Wege, streng getrennt:
//   ini_controls()     Einstellungen, gespeichert in sacred.ini (die Engine liest sie selbst, kein Schalter)
//   switch_controls()  Entwickler-Schalter, gespeichert in launcher.ini, beim Start an die Kommandozeile gehängt.
//                      Leeres Feld: kein Schalter. sacred.ini und damit der Original-Modus bleiben unberührt.
#include <map>
#include <string>
#include <vector>

#include "ui/settings.h"

namespace sacred::launcher {

enum class Field {
    Check,       // Kästchen: "1" an; ini: "0" aus, Schalter: "" aus
    Choice,      // Auswahlliste mit festen Werten
    Number,      // ganze Zahl von lo bis hi
    Decimal,     // Zahl mit Punkt ab lo
    Text,        // freier Text
    Resolution,  // Kombobox, frei eintippbar
    OpenFile,    // Textfeld mit "..." (vorhandene Datei)
    SaveFile,    // Textfeld mit "..." (neue Datei)
    Cell,        // CX,CY[,E]
};

struct FieldChoice {
    const char* value;
    const wchar_t* label;
};

struct IniControl {
    const char* key;
    Field field;
    int id;
    const char* control;  // Name der Ressource, für den Test gegen launcher.rc
    int lo = 0, hi = 0;
    std::vector<FieldChoice> choices;
};

struct SwitchControl {
    const char* name;
    Field field;
    int id;
    const char* control;
    double lo = 0, hi = 0;  // Number, Decimal (hi 0: ohne Obergrenze)
    std::vector<FieldChoice> choices;
    bool changes_original = false;  // verändert Bild oder Ablauf: im Original-Modus weggelassen und ausgegraut
};

// Schalter, die dasselbe tun wie ein Bedienelement einer Einstellung oder eines Ordners. Der Launcher setzt sie
// nicht, er schreibt die Einstellung (-res und -skipintro würden sonst den Original-Modus überstimmen).
struct SwitchAlias {
    const char* name;
    const char* control;
};

const std::vector<IniControl>& ini_controls();
const std::vector<SwitchControl>& switch_controls();
const std::vector<SwitchAlias>& switch_aliases();

// Wert eines Schlüssels, wie ihn format_settings schreibt; "" für unbekannte Schlüssel.
std::string ini_value(const UiSettings& s, const std::string& key);
// Setzt einen Wert mit den Regeln der Engine (parse_settings). false, wenn sie ihn nicht annimmt; s bleibt dann.
bool set_ini_value(UiSettings* s, const std::string& key, const std::string& value);

// Prüft die Eingabe eines Schalterfelds und bringt sie in die Form für launcher.ini und Kommandozeile. Leer ist
// immer gültig. false mit *error (englisch, für das Fenster).
bool check_switch_value(const SwitchControl& c, const std::string& in, std::string* out, std::string* error);

// Die Entwickler-Schalter als Teil der Kommandozeile, in der Reihenfolge der Tabelle. values: Name ("-load") und
// Wert; leere und ungültige Werte entfallen, im Original-Modus auch die mit changes_original.
std::string developer_arguments(const std::map<std::string, std::string>& values, bool original_mode);

}  // namespace sacred::launcher
