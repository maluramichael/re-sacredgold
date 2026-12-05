#pragma once
// Gemeinsamer Container der Sacred-Archive (PAK/*.pak, World/*.PAK, World/sectors.keyx).
//
// Aufbau (belegt an allen Archiven der GOG 2.28 durch tests/test_assets.cpp, Formatwissen aus
// openheilig/research formats/pak-containers.md und zarcsis/OpenSacred docs/02-data-formats.md §1):
//   0x000 char[3] Kennung, u8 Version
//   0x004 u32 Anzahl Einträge (bei allen Archiven der Verkaufsfassung an dieser Stelle)
//   ...   weitere u32-Felder, Rest bis 0x100 Nullen oder 0xCC
//   0x100 Verzeichnis count x { u32 flags; u32 offset; u32 size } mit absoluten Offsets
// Ohne Verzeichnis (Datensätze fester Länge direkt ab 0x100): CIF, WPN, MHP, WLK.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/file.h"

namespace sacred {

struct PakEntry {
    uint32_t flags = 0;
    uint32_t offset = 0;
    uint32_t size = 0;  // je nach Archiv Nutzlast ohne Kopf oder entpackte Größe, siehe Leser
};

class PakFile {
public:
    static constexpr size_t kHeaderSize = 0x100;

    explicit PakFile(const std::string& path);

    const std::string& path() const { return file_->path(); }
    std::string magic() const { return magic_; }
    uint8_t version() const { return version_; }
    uint32_t count() const { return count_; }
    uint64_t file_size() const { return file_->size(); }
    // Kopf als Bytes (0x100), für archivspezifische Felder.
    ByteView header() const { return {header_.data(), header_.size()}; }

    // Verzeichnis vorhanden (alle außer CIF, WPN, MHP, WLK).
    bool has_index() const { return !entries_.empty(); }
    const std::vector<PakEntry>& entries() const { return entries_; }
    const PakEntry& entry(uint32_t i) const;

    // Ende des Eintrags in der Datei: nächster größerer Offset eines anderen Eintrags oder Dateiende.
    // Nötig, weil size bei TEX und MDL nicht immer die Länge auf der Platte ist (pak-containers.md,
    // Korrektur 2026-10-04: die letzten MIX-Atlanten geben die entpackte Größe an).
    uint64_t physical_end(uint32_t i) const;

    // Liest Bytes an beliebiger Stelle der Datei.
    std::vector<uint8_t> read(uint64_t offset, size_t count) const { return file_->read_at(offset, count); }
    void read(uint64_t offset, void* dst, size_t count) const { file_->read_at(offset, dst, count); }
    // Liest den ganzen Eintrag bis physical_end.
    std::vector<uint8_t> read_physical(uint32_t i) const;

    // Datensätze fester Länge (ohne Verzeichnis): (Dateigröße - 0x100) / count.
    size_t fixed_stride() const;

private:
    std::unique_ptr<RandomAccessFile> file_;
    std::vector<uint8_t> header_;
    std::string magic_;
    uint8_t version_ = 0;
    uint32_t count_ = 0;
    std::vector<PakEntry> entries_;
    std::vector<uint32_t> sorted_offsets_;  // verschiedene Offsets aufsteigend, für physical_end
};

// Kennungen ohne Verzeichnis (Datensätze fester Länge ab 0x100).
bool pak_magic_is_fixed_record(const std::string& magic);

}  // namespace sacred
