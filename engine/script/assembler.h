#pragma once
// Kleiner NetScript-Assembler: liest die Textform des Disassemblers (disasm.h) zurück in Bytecode, damit Mods
// einzelne Funktionen nach Namen ersetzen oder neue hinzufügen können (docs/mods.md "Skripte", Empfehlung aus
// docs/module-script.md Stufe 1). Eigene Festlegung der Engine, das Original kennt kein Textformat.
//
// Datei (UTF-8 oder Windows-1252, Zeichenketten gehen als Bytes durch):
//   ; Kommentar (auch // oder # ohne folgende Ziffer)
//   funktion "Name" [quest=<n>] [region=<n>]     neue Funktion oder Ersatz der gleichnamigen
//     SetVar 01:"MeineVariable" 0B:5             ein Datensatz je Zeile, Form wie format_record
//     IF 48:5,"MeineVariable"
//     CallFunktion 01:"AndereFunktion"
//   ende
// Auch die Kopfzeile des Disassemblers gilt: #<index> @<stelle> +<länge> quest=<n> region=<n> "Name", und
// Datensatzzeilen dürfen mit der Stelle beginnen ("  12  SetVar ..."), so dass disassemble_function unverändert
// zurückgelesen werden kann. Ohne quest/region behält ein Ersatz die Werte der Originalfunktion, eine neue
// Funktion bekommt -1 und 0.
//
// Operanden "TT" oder "TT:wert" mit dem Tag TT in Hex; der Wert richtet sich nach der Breite des Tags
// (netscript.h TagKind): Zahl, (Zahl,Zahl,...), "Text", Zahl,"Text", Zahl,"Text","Text", @"Positionsname",
// $"Variablenname". In Zeichenketten steht \xNN für ein Byte, \" und \\ für sich selbst.
// Sonderformen: DialogEintrag "Name" fn=<n> bild=<n> (80-Byte-Satz {-1, Name[64], fn, bild, 0}), BlockWahl <n>.
#include <cstdint>
#include <string>
#include <vector>

namespace sacred::script {

struct AsmFunction {
    std::string name;
    bool has_quest = false;
    int32_t quest = -1;
    bool has_region = false;
    int32_t region = 0;
    std::vector<uint8_t> code;
    int line = 0;     // Zeile der Kopfzeile
    bool ok = true;   // false, wenn ein Datensatz nicht übersetzt werden konnte
};

struct AsmResult {
    std::vector<AsmFunction> functions;
    std::vector<std::string> errors;  // "Zeile n: ..."
};

// Übersetzt eine ganze Datei. Fehlerhafte Funktionen stehen mit ok = false in der Liste.
AsmResult assemble(const std::string& text);
// Ein Datensatz ohne Stelle ("SetVar 01:\"X\" 0B:1"), hängt an out an. false mit *error bei Fehlern.
bool assemble_record(const std::string& line, std::vector<uint8_t>& out, std::string* error);
// Typ zum Namen aus opcodes.h (ohne Rücksicht auf Groß-/Kleinschreibung) oder "Op<n>", -1 wenn unbekannt.
int opcode_by_name(const std::string& name);

}  // namespace sacred::script
