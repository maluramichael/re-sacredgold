#pragma once
// global.res: die Texte des Spiels (scripts/<sprache>/global.res, GOG 2.28 nur "us").
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp; Formatwissen aus OpenSacred
// docs/02-data-formats.md §8 und openheilig formats/global-res.md "Layout", "The first u32 is a count"):
//   0x00 u32 Anzahl n. Bei 23.123 Einträgen (0x5A53) lesen sich die Bytes wie "SZ\0\0"; es ist aber die
//        Anzahl (openheilig), belegt: 4 + n * 16 ist genau der Beginn des ersten Textes.
//   0x04 n x { u32 kennung; u32 offset; u32 flags; u32 länge } aufsteigend nach Kennung, ohne Doppel.
//   Texte UTF-16LE ohne Nullzeichen, lückenlos bis Dateiende. Ein Text liegt bei offset + 4 (offset zählt
//   ab Byte 4, OpenSacred; openheilig sagt dasselbe als "UTF-16LE at offset+4"), länge in Bytes.
//   flags ist in 4 Einträgen nicht 0 (1, 1, 3, 5), Bedeutung unbekannt.
//
// Kennung = sacred_hash(name). Zahlen als Namen werden dezimal geschrieben und dann gehasht
// ("res:9400" ist der Text mit Kennung sacred_hash("9400"), openheilig "Two namespaces, one file").
//
// Mods (mods/mod_set.h): load() legt die Texte aus text/<sprache>.txt des aktiven ModSet darüber; die Sprache
// ist der Name des Ordners, in dem die global.res liegt ("us"). Schlüssel "name" gilt als sacred_hash(name)
// (eine Zahl wie "1043" damit als Text 1043), "0x<hex>" als Kennung selbst.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Hash eines Namens wie der Client (OpenSacred §8 nach sacred-sdk, openheilig "The hash"):
// h = 0 als int32; je Byte c: a-z groß, h = int32(h * 113 + c) % 999999991 mit 32-Bit-Überlauf und
// C-Rest (Vorzeichen des Dividenden); Ergebnis h & 0x7fffffff. Bytes ab 0x80 gehen vorzeichenerweitert
// ein (openheilig: toupper auf dem vorzeichenerweiterten Byte); das ist an keinem bekannten Namen
// nachgeprüft (vermutet).
uint32_t sacred_hash(const std::string& name);
// Kennung einer Zahl: Hash ihrer Dezimalschreibweise (sacred_hash_number(1024) == sacred_hash("1024")).
uint32_t sacred_hash_number(uint32_t number);

// UTF-8 nach UTF-16LE (Bytes). Ungültige Bytefolgen werden zu U+FFFD.
std::vector<uint8_t> utf8_to_utf16le(const std::string& text);

// UTF-16LE (Bytes) nach UTF-8. Ungepaarte Ersatzzeichen werden zu U+FFFD; *bad zählt sie.
std::string utf16le_to_utf8(const uint8_t* data, size_t bytes, size_t* bad = nullptr);

struct TextEntry {
    uint32_t id = 0;
    uint32_t offset = 0;  // ab Byte 4 der Datei
    uint32_t flags = 0;   // Bedeutung unbekannt, roh
    uint32_t length = 0;  // Bytes UTF-16LE
};

class TextTable {
public:
    TextTable() = default;
    // Übernimmt die Bytes einer global.res und prüft den Aufbau (wirft bei Fehlern).
    explicit TextTable(std::vector<uint8_t> data);
    static TextTable load(const std::string& path);

    size_t size() const { return entries_.size(); }
    const std::vector<TextEntry>& entries() const { return entries_; }

    // Binäre Suche nach Kennung, nullptr wenn es den Text nicht gibt.
    const TextEntry* find(uint32_t id) const;
    bool contains(uint32_t id) const { return find(id) != nullptr; }
    // Rohe UTF-16LE-Bytes eines Eintrags.
    ByteView utf16(const TextEntry& e) const;
    std::string utf8(const TextEntry& e) const;

    // Text nach Kennung, nach Name oder nach Zahl; leer, wenn es ihn nicht gibt (find unterscheidet).
    std::string text(uint32_t id) const;
    std::string text_by_name(const std::string& name) const { return text(sacred_hash(name)); }
    std::string text_by_number(uint32_t number) const { return text(sacred_hash_number(number)); }

    // Ersetzt Texte mit vorhandener Kennung und fügt neue hinzu (Mods). Rückgabe: Zahl der neuen Einträge.
    size_t set_texts(const std::vector<std::pair<uint32_t, std::string>>& texts);
    // Kennung eines Mod-Schlüssels: "0x<hex>" wörtlich, sonst sacred_hash(key).
    static uint32_t key_id(const std::string& key);

private:
    std::vector<uint8_t> data_;
    std::vector<TextEntry> entries_;
};

}  // namespace sacred
