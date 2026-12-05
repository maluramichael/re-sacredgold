#pragma once
// Namen und Einordnung der 141 NetScript-Datensatztypen (0x00-0x8C).
//
// Namen: Schlüsselwörter des im Original eingebauten Skriptübersetzers. OpenSacred docs/re/netscript.md "Keyword
// resolvers of the compiler" (fünf Auflöser 0x451BE0, 0x452370, 0x452130, 0x452200, 0x4522C0, 135 Typen) und
// openheilig formats/generated/script-opcode-names.tsv (zwei Tabellen, 120 Typen) stimmen in den 120 gemeinsamen
// Typen überein. Für 122 und 123 widersprechen sie sich (siehe docs/module-script.md, an den Daten entschieden).
// Typen ohne Schlüsselwort (0, 39, 40, 41, 42, 47) tragen hier eigene Namen.
#include <cstdint>

namespace sacred::script {

// Woher der Name stammt.
enum class NameSource : uint8_t {
    Keyword,      // Schlüsselwort in beiden Quellen
    KeywordOS,    // Schlüsselwort nur bei OpenSacred (Abschnitte, Direktiven, Dialogbefehle)
    Own,          // kein Schlüsselwort im Original, eigener Name
};

// Wie der eigene Interpreter den Typ behandelt.
enum class Handling : uint8_t {
    Flow,       // Ablaufsteuerung im Interpreter (IF/ELSE/ELSEIF, Blöcke, Ende, Neustart)
    Variable,   // Variablen und Bits im Interpreter
    Quest,      // Questzustand im Interpreter, Welt über den Host
    Call,       // Funktionsaufruf über Vectoren
    Table,      // Tabellen des Interpreters (DefPos, Dialogtabelle)
    Host,       // betrifft die Welt: an den Host
    Template,   // Teil der Questvorlagen (dynamische Quests), im Original nie ausgeführt
    NoCase,     // die Sprungtabelle des Originals hat keinen Fall: wird übersprungen
};

struct OpcodeInfo {
    const char* name;
    NameSource source;
    Handling handling;
    const char* text;  // eigene Kurzbeschreibung mit Herkunft
};

// Info zu einem Typ; für Typen über 140 ein Eintrag "?" mit Handling::NoCase.
const OpcodeInfo& opcode_info(uint16_t op);
// Name oder "Op<n>" für unbekannte Typen (in einen eigenen Puffer der Funktion, nicht threadsicher).
const char* opcode_name(uint16_t op);

// Typen, die in der Sprungtabelle des Originals (0x4784C0) auf den Standardfall 0x4784B3 zeigen: 6, 9, 16, 27-30,
// 34, 42, 62, 80-85, 101, 102 (18 Einträge, belegt 05.12.2026 an den Bytes der GOG-Exe).
bool original_has_case(uint16_t op);

}  // namespace sacred::script
