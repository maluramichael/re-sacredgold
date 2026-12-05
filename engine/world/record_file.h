#pragma once
// Datensätze fester Länge hinter einem PAK-Verzeichnis (World/Static.PAK, World/Floor.PAK, PAK/tiles.pak,
// PAK/Items.pak), gelesen über einen kleinen Seitenspeicher statt dauerhaft im Speicher.
//
// Belegt an allen vier Dateien der GOG 2.28 (tests/test_world.cpp, world_records_contiguous): das Verzeichnis
// (0x100 + count x 12 Byte) zählt die Datensätze lückenlos hintereinander auf, Eintrag i liegt bei
// 0x100 + count * 12 + i * stride. So braucht es das Verzeichnis nicht im Speicher (Floor.PAK hat
// 6.713.136 Einträge, das wären 80 MB); der Konstruktor prüft Anfang, Mitte und Ende, der Test alle.
// Formatwissen: OpenSacred docs/02 §1 und §5.5, openheilig formats/pak-containers.md.
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/file.h"

namespace sacred {

class RecordFile {
public:
    // magic: erwartete Kennung (z. B. "OBJ"), stride: Datensatzlänge in Byte.
    RecordFile(const std::string& path, const char* magic, size_t stride);

    const std::string& path() const { return file_->path(); }
    uint32_t count() const { return count_; }
    size_t stride() const { return stride_; }
    uint8_t version() const { return version_; }
    // Dateiposition des ersten Datensatzes (Ende des Verzeichnisses).
    uint64_t data_offset() const { return data_offset_; }
    const RandomAccessFile& file() const { return *file_; }

    // Datensatz i (stride Byte). Die Sicht gilt bis zum nächsten Aufruf von record().
    ByteView record(uint32_t i) const;

    // Liest das Verzeichnis ab Eintrag first (count Einträge zu je 12 Byte), für Prüfungen.
    std::vector<uint8_t> read_directory(uint32_t first, uint32_t n) const;

private:
    static constexpr size_t kPageSize = 64 * 1024;
    static constexpr size_t kMaxPages = 96;

    const uint8_t* page(uint64_t page_index) const;

    std::unique_ptr<RandomAccessFile> file_;
    size_t stride_ = 0;
    uint32_t count_ = 0;
    uint8_t version_ = 0;
    uint64_t data_offset_ = 0;
    // Seitenspeicher mit LRU-Reihenfolge (vorne = zuletzt benutzt).
    mutable std::list<std::pair<uint64_t, std::vector<uint8_t>>> pages_;
    mutable std::map<uint64_t, std::list<std::pair<uint64_t, std::vector<uint8_t>>>::iterator> page_index_;
    mutable std::vector<uint8_t> straddle_;  // Datensatz über eine Seitengrenze
};

}  // namespace sacred
