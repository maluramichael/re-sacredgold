#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Every path in the engine is UTF-8, also the names from list_directory. Only the functions that call the system
// convert it (Windows: UTF-16 and the W functions).
#ifdef _WIN32
std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& text);
#endif
// std::fopen for such a path, nullptr if it does not open.
std::FILE* open_file(const std::string& path, const char* mode);
// Text of a hand-written file: bytes that are no valid UTF-8 are read in the code page of the system (Windows),
// elsewhere they stay as they are.
std::string utf8_or_ansi(const std::string& text);

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);
void write_file(const std::string& path, const std::vector<uint8_t>& data);
// Schreibt in <path>.tmp und benennt um: die Datei ist danach ganz neu oder unverändert. false statt Ausnahme.
bool write_file_atomic(const std::string& path, const std::vector<uint8_t>& data);

bool file_exists(const std::string& path);
bool directory_exists(const std::string& path);

// Verbindet zwei Pfadteile mit genau einem Trennzeichen (Windows Backslash, sonst Schrägstrich). Ein Pfad aus dem
// Spiel darf beide Trenner tragen: native_path macht daraus die des Systems.
std::string path_join(const std::string& a, const std::string& b);
std::string native_path(std::string path);

// Verzeichnis der laufenden Exe (ohne abschließendes Trennzeichen).
std::string exe_directory();

// Verzeichnisse, ein Eintrag je Datei oder Ordner (ohne "." und ".."). Fehlt der Ordner, ist die Liste leer.
struct DirEntry {
    std::string name;
    bool is_dir = false;
};
std::vector<DirEntry> list_directory(const std::string& dir);
// Legt einen Ordner an. true auch, wenn er schon da ist.
bool make_directory(const std::string& path);
bool remove_file(const std::string& path);
bool remove_directory(const std::string& path);
// Kopiert eine Datei und überschreibt ein vorhandenes Ziel.
bool copy_file(const std::string& from, const std::string& to);
// Benennt um und ersetzt ein vorhandenes Ziel (Speichern über eine Zwischendatei).
bool replace_file(const std::string& from, const std::string& to);
// Ordner für Temporäres (mit abschließendem Trennzeichen entfällt: ohne).
std::string temp_directory();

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
