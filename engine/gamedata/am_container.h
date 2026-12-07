#pragma once
// Der Abschnittsbehälter der Heldendateien (AMH: Templates/*.ptx, save/hero*.pax) und der Spielstände (AMS:
// Save/GAMEnn.PAK). Beide schreibt das Original gleich:
//   0x000 "AMH" oder "AMS", u8 Version; u32 @4 Zahl der Plätze im Verzeichnis (16 bzw. 64).
//   0x100 je Platz { u32 kennung; u32 offset; u32 größe }, freie Plätze mit Kennung 0.
//   Die Abschnitte folgen in Platzreihenfolge. Gepackt: u32 0xBAADC0DE, u32 gepackte Länge, 24 Byte 0, zlib; entpackt
//   "größe" Bytes. Gepackt werden nur einige Abschnitte, dann unter eigener Kennung (Tabelle 0x891EDC, 0x607520).
//   Ungepackt gilt die Strecke bis zum nächsten Abschnitt: "größe" stimmt dort nicht immer (AMS 0x92 und 0x9B stehen
//   mit 0 im Verzeichnis, 0x80 mit 64 bei 14 Byte auf der Platte).
// Alle Längen werden gegen die Datei geprüft, entpackt wird höchstens kAmMaxSection.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

constexpr uint32_t kAmCompressed = 0xBAADC0DEu;
constexpr size_t kAmMaxSection = 32u << 20;  // der größte echte Abschnitt (Queststand eines Spielstands) hat 7,8 MiB

struct AmEntry {
    uint32_t tag = 0;
    uint32_t offset = 0;
    uint32_t size = 0;  // laut Verzeichnis
    size_t disk = 0;    // Bytes bis zum nächsten Abschnitt bzw. Dateiende
};

struct AmDirectory {
    std::string magic;  // "AMH" oder "AMS"
    uint8_t version = 0;
    std::vector<AmEntry> entries;  // belegte Plätze in Platzreihenfolge

    const AmEntry* find(uint32_t tag) const;
};

// Liest Kopf und Verzeichnis; wirft std::runtime_error bei fremder Kennung oder unstimmigen Längen.
AmDirectory am_directory(ByteView file);

// Nutzlast eines Abschnitts, entpackt falls gepackt (compressed sagt es). Wirft bei kaputten Daten.
std::vector<uint8_t> am_unpack(ByteView file, const AmEntry& e, bool* compressed = nullptr);

}  // namespace sacred
