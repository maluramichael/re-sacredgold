#include "core/file.h"

#include <windows.h>

#include <cstdio>
#include <memory>
#include <stdexcept>

namespace sacred {

std::vector<uint8_t> read_file(const std::string& path) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "rb"), &std::fclose);
    if (!f) throw std::runtime_error("Datei nicht lesbar: " + path);
    std::fseek(f.get(), 0, SEEK_END);
    long size = std::ftell(f.get());
    std::fseek(f.get(), 0, SEEK_SET);
    if (size < 0) throw std::runtime_error("Dateigröße unbekannt: " + path);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (size > 0 && std::fread(data.data(), 1, data.size(), f.get()) != data.size())
        throw std::runtime_error("Datei unvollständig gelesen: " + path);
    return data;
}

void write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f) throw std::runtime_error("Datei nicht schreibbar: " + path);
    if (!data.empty() && std::fwrite(data.data(), 1, data.size(), f.get()) != data.size())
        throw std::runtime_error("Datei unvollständig geschrieben: " + path);
}

bool write_file_atomic(const std::string& path, const std::vector<uint8_t>& data) {
    // Erst in eine Hilfsdatei, dann umbenennen: ein Abbruch lässt keine halbe Datei zurück.
    const std::string tmp = path + ".tmp";
    try {
        write_file(tmp, data);
    } catch (const std::exception&) {
        DeleteFileA(tmp.c_str());
        return false;
    }
    // WRITE_THROUGH: erst zurück, wenn die Umbenennung auf der Platte steht.
    if (MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileA(tmp.c_str());
    return false;
}

bool file_exists(const std::string& path) {
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool directory_exists(const std::string& path) {
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

std::string exe_directory() {
    char buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf, n);
    size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

RandomAccessFile::RandomAccessFile(const std::string& path) : path_(path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Datei nicht lesbar: " + path);
    file_ = file;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        CloseHandle(file);
        file_ = nullptr;
        throw std::runtime_error("Dateigröße unbekannt: " + path);
    }
    size_ = static_cast<uint64_t>(size.QuadPart);
}

RandomAccessFile::~RandomAccessFile() {
    if (file_) CloseHandle(file_);
}

void RandomAccessFile::read_at(uint64_t offset, void* dst, size_t count) const {
    if (offset > size_ || count > size_ - offset) throw std::runtime_error("Lesen hinter dem Dateiende: " + path_);
    if (count == 0) return;
    // OVERLAPPED trägt die Position, so braucht es kein SetFilePointer (geht ab XP auch synchron).
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(offset & 0xffffffffu);
    ov.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD got = 0;
    if (!ReadFile(static_cast<HANDLE>(file_), dst, static_cast<DWORD>(count), &got, &ov) || got != count)
        throw std::runtime_error("Datei nicht vollständig gelesen: " + path_);
}

std::vector<uint8_t> RandomAccessFile::read_at(uint64_t offset, size_t count) const {
    std::vector<uint8_t> out(count);
    read_at(offset, out.data(), count);
    return out;
}

std::vector<uint8_t> RandomAccessFile::read_up_to(uint64_t offset, size_t count) const {
    if (offset >= size_) return {};
    uint64_t n = size_ - offset < count ? size_ - offset : count;
    return read_at(offset, static_cast<size_t>(n));
}

}  // namespace sacred
