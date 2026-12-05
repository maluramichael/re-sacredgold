#pragma once
// NetScript-Bytecode: FunkCode.bin, StartCode.bin, QuestCode.bin, QuestPoolCode.bin.
//
// Ein Datensatz ist "u16 Typ, u16 Länge (mit den 4 Kopfbytes), Operanden". Jeder Operand beginnt mit einem
// Markenbyte (Tag), das die Breite der Nutzlast festlegt. Herkunft: OpenSacred docs/02-data-formats.md §7.1 und
// docs/re/netscript.md "Operand reader FUN_00472BC0" (GOG-Exe 2.28, Leser 0x472BC0, 40 Handler); openheilig
// formats/script-bytecode.md beschreibt dieselbe Rahmung (abweichende Tag-Tabelle aus einer Linux-Fassung, an den
// Daten widerlegt, siehe docs/module-script.md). Belegt am 05.12.2026: alle 80 Code-Dateien der 20 Verzeichnisse
// werden ohne Rest gelesen (tests/test_script.cpp), 2.203.278 Datensätze, 113 Typen.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred::script {

// Breite der Nutzlast eines Tags (eigene Namen, Einteilung nach docs/re/netscript.md "Handlers").
enum class TagKind : uint8_t {
    Error,     // 00, 17, 18, 21, 22, 76, 94, A2-FF: der Leser bricht den Datensatz ab (kommt nicht vor)
    Marker,    // ohne Nutzlast (66 Tags und 71)
    U8,        // 28, 8B
    U16,       // 03 0A 6B 6C 9B 9C 93
    U16x2,     // 84
    U16x4,     // 15
    I32,       // 02 11 36 75 1C 53-57 86 1D 3B 73 7E 7F 8C 90
    I32x2,     // 33 87 88 89 34 79
    I32x3,     // 19 20 2A 4D 35
    I32x4,     // 3D
    Str,       // nullterminierte Zeichenkette
    Str2,      // zwei Zeichenketten (3A, 92)
    I32Str,    // i32 und Zeichenkette (6F, 7A)
    Expr,      // i32, Zeichenkette, bei negativem i32 und folgendem Nicht-Null-Byte ein zweiter Ausdruck (48-4A, 5D, 5E, 6D, 6E)
    Position,  // drei i32 oder 0xFFFFFFFE und ein Positionsname (04 0C 0D 3C)
    VarNum,    // i32 oder 0xFFED2979 und ein Variablenname (0B 38 5F)
    U8OptStr,  // u8, bei 1 eine Zeichenkette (37 4B)
    I32OrRef,  // i32 oder ein Variablenverweis "9F EF BE ED FE name" an seiner Stelle (1F)
    Ref,       // Variablenverweis, der am Tag selbst beginnt (9F)
};

TagKind tag_kind(uint8_t tag);

// Wächter der Varianten (docs/re/netscript.md: 0x474181/0x47463F, 0x47487C, FUN_00453970).
constexpr uint32_t kPositionNameSentinel = 0xFFFFFFFEu;
constexpr uint32_t kVariableNameSentinel = 0xFFED2979u;

// Ein gelesener Operand. Zahlen in v[0..count-1], Zeichenketten in s und s2 (Rohbytes, Windows-1252).
struct Operand {
    uint8_t tag = 0;
    TagKind kind = TagKind::Marker;
    uint8_t count = 0;        // Anzahl gültiger Zahlen in v
    bool named = false;       // Position oder Zahl als Name statt Wert (Wächter oder Verweis)
    bool has_s2 = false;      // zweite Zeichenkette vorhanden
    bool truncated = false;   // Nutzlast endete hinter dem Datensatz (11 Fälle von Typ 50, Tag 2A)
    int32_t v[4] = {0, 0, 0, 0};
    std::string s;
    std::string s2;
};

// Ein Datensatz. offset ist die Stelle des Kopfs in der Datei.
struct Record {
    uint16_t op = 0;
    uint16_t length = 0;
    uint32_t offset = 0;
    std::vector<Operand> operands;
    ByteView body;            // Nutzbytes ohne Kopf
    bool raw = false;         // Typen 40 und 41: kein Tag-Strom, Rumpf in body
    bool truncated = false;   // ein Operand reichte über das Ende hinaus
    bool error_tag = false;   // ein Fehler-Tag beendete den Strom vor dem Ende

    // Erster Operand mit diesem Tag, sonst nullptr.
    const Operand* find(uint8_t tag) const;
    // Letzter Operand mit diesem Tag, sonst nullptr.
    const Operand* find_last(uint8_t tag) const;
    // Anzahl Operanden mit diesem Tag.
    size_t count(uint8_t tag) const;
};

// Typen ohne Tag-Strom (docs/re/netscript.md "Record walker"): 40 ist ein Eintrag der Dialogtabelle (80 Byte),
// 41 ein Blockwähler (u16 1..5).
constexpr uint16_t kOpDialogEntry = 40;
constexpr uint16_t kOpBlockSelect = 41;
constexpr size_t kDialogEntrySize = 80;

// Liest den Datensatz bei offset. Wirft std::runtime_error, wenn der Kopf nicht passt (Länge unter 4 oder über das
// Dateiende). Ein Operand, der über das Datensatzende reicht, wird wie im Original aus den folgenden Bytes gelesen,
// soweit die Datei reicht, und markiert (Record::truncated).
void decode_record(ByteView file, size_t offset, Record& out);

// Nur Kopf lesen: Typ und Länge, ohne Operanden. Gibt false zurück, wenn kein vollständiger Kopf passt.
bool peek_header(ByteView file, size_t offset, uint16_t& op, uint16_t& length);

// Ergebnis eines Durchlaufs über eine ganze Code-Datei.
struct CodeScan {
    uint32_t records = 0;
    uint32_t rest = 0;            // Bytes hinter dem letzten vollständigen Datensatz
    uint32_t truncated = 0;       // Datensätze mit abgeschnittenem Operanden
    uint32_t truncated_op50 = 0;  // davon Typ 50 (TriggerPatch)
    uint32_t error_tags = 0;      // Datensätze, deren Strom an einem Fehler-Tag endete
    uint32_t inexact = 0;         // Datensätze, deren Operanden den Rumpf nicht genau verbrauchen
    uint32_t per_op[256] = {};    // Zählung je Typ (0..255; Typen über 255 zählen in rest_ops)
    uint32_t rest_ops = 0;
};

// Läuft über alle Datensätze von data und zählt. Bricht bei einem kaputten Kopf ab (rest > 0).
CodeScan scan_code(ByteView data);

// Ruft fn(const Record&) für jeden Datensatz auf. Gibt die Stelle hinter dem letzten gelesenen Datensatz zurück.
template <typename Fn>
size_t for_each_record(ByteView data, Fn&& fn) {
    size_t pos = 0;
    Record rec;
    uint16_t op = 0, len = 0;
    while (peek_header(data, pos, op, len) && len >= 4 && pos + len <= data.size) {
        decode_record(data, pos, rec);
        fn(static_cast<const Record&>(rec));
        pos += len;
    }
    return pos;
}

// Größter Typ der Sprungtabelle des Originals (0x00-0x8C, 141 Einträge, docs/re/netscript.md "Record walker").
constexpr uint16_t kMaxOpcode = 140;

}  // namespace sacred::script
