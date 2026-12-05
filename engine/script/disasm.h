#pragma once
// Lesbare Ausgabe von NetScript-Datensätzen: Typname, dann Operanden als "tag:wert".
// Beispiel: "SetVar 01:\"PoolDLG\" 0B:0". Die Ausgabe enthält Namen und Textschlüssel aus den Spieldaten und ist nur
// für die Konsole gedacht, nicht für Dateien im Repository.
#include <string>

#include "script/netscript.h"
#include "script/script_tree.h"

namespace sacred::script {

// Ein Operand, z. B. 04:(3239,2525,0), 04:@"novizin1", 0B:$"Var".
std::string format_operand(const Operand& o);
// Ein Datensatz in einer Zeile, ohne Zeilenende.
std::string format_record(const Record& r);
// Ein Funktionsblock: Kopfzeile mit Index, Name, Stelle, Länge, Quest, Region, dann je Datensatz eine eingerückte
// Zeile mit Stelle relativ zum Block.
std::string disassemble_function(const ScriptTree& tree, int index);
// Ein ganzer Strom (StartCode.bin, QuestCode.bin), höchstens max_records Zeilen (0 = alle).
std::string disassemble_stream(ByteView code, size_t max_records = 0);

}  // namespace sacred::script
