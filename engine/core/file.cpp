// Plattformfreier Teil von core/file.h: ganze Dateien lesen und schreiben, Lesen an einer Stelle als Vektor. Der Rest
// liegt in file_win32.cpp (Windows) und file_posix.cpp (macOS).
#include "core/file.h"

#include <cstdio>
#include <memory>
#include <stdexcept>

namespace sacred {

std::vector<uint8_t> read_file(const std::string& path) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(native_path(path).c_str(), "rb"), &std::fclose);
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
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(native_path(path).c_str(), "wb"), &std::fclose);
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
        remove_file(tmp);
        return false;
    }
    if (replace_file(tmp, path)) return true;
    remove_file(tmp);
    return false;
}
std::vector<uint8_t> RandomAccessFile::read_at(uint64_t offset, size_t count) const {
    if (offset > size_ || count > size_ - offset) throw std::runtime_error("Read beyond the end of the file: " + path_);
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
