#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);
void write_file(const std::string& path, const std::vector<uint8_t>& data);
// Schreibt in <path>.tmp und benennt um: die Datei ist danach ganz neu oder unverändert. false statt Ausnahme.
bool write_file_atomic(const std::string& path, const std::vector<uint8_t>& data);

bool file_exists(const std::string& path);
bool directory_exists(const std::string& path);

// Verbindet zwei Pfadteile mit genau einem Backslash.
std::string path_join(const std::string& a, const std::string& b);

// Verzeichnis der laufenden Exe (ohne abschließenden Backslash).
std::string exe_directory();

// Datei mit Lesen an beliebiger Stelle. Die großen Archive (texture.pak 860 MB, models.pak 434 MB,
// sound.pak 392 MB, Floor.PAK 188 MB) passen zusammen nicht in den Adressraum eines 32-Bit-Prozesses,
// deshalb kein Einblenden, sondern ReadFile an der gewünschten Stelle. Nicht threadsicher.
class RandomAccessFile {
public:
    explicit RandomAccessFile(const std::string& path);
    ~RandomAccessFile();
    RandomAccessFile(const RandomAccessFile&) = delete;
    RandomAccessFile& operator=(const RandomAccessFile&) = delete;

    uint64_t size() const { return size_; }
    const std::string& path() const { return path_; }

    // Liest genau count Bytes ab offset, wirft bei Fehler oder Dateiende.
    void read_at(uint64_t offset, void* dst, size_t count) const;
    std::vector<uint8_t> read_at(uint64_t offset, size_t count) const;
    // Liest höchstens count Bytes (kürzer am Dateiende).
    std::vector<uint8_t> read_up_to(uint64_t offset, size_t count) const;

private:
    std::string path_;
    void* file_ = nullptr;
    uint64_t size_ = 0;
};

}  // namespace sacred
