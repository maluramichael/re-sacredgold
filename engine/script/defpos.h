#pragma once
// DefPos.bin: ein Zwischenspeicher, den das Original selbst schreibt und beim Laden nur annimmt, wenn das erste u32
// 0x4D2 ist (OpenSacred docs/02-data-formats.md §7.1, Lader 0x46FC5C). Die ausgelieferten Dateien tragen diese
// Kennung nicht, das Original baut die Tabellen deshalb aus den Skripten neu (DefPos-Datensätze 23 und
// Dialogeinträge 40). Die Engine braucht die Datei also nicht; gelesen wird nur, was an den Dateien belegt ist:
//   u32 n; n x 100 Byte {u32 0; char name[64]; i32 x; i32 y; i32 -1; i32 -1; 16 x 0xCC}; u32 m; m x 80 Byte.
// Belegt am 05.12.2026: alle 20 Dateien gehen damit ohne Rest auf, alle Positionen haben die Füllbytes.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred::script {

struct DefPosFile {
    struct Position {
        std::string name;
        int32_t x = 0, y = 0;
        int32_t a = 0, b = 0;   // in den Dateien -1, -1 (Radius und Stufe im Laufzeitformat, vermutet)
        bool padding_ok = true; // erstes u32 0 und 16 x 0xCC
    };
    bool client_cache = false;            // erstes u32 0x4D2: Laufzeitformat des Originals, hier nicht gelesen
    std::vector<Position> positions;
    std::vector<ByteView> dialog_entries; // je 80 Byte, Aufbau wie Datensatz 40
    size_t rest = 0;
};

constexpr uint32_t kDefPosCacheMagic = 0x4D2;

DefPosFile parse_defpos(ByteView data);

}  // namespace sacred::script
