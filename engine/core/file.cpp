// Plattformfreier Teil von core/file.h: ganze Dateien lesen und schreiben, Lesen an einer Stelle als Vektor. Der Rest
// liegt in file_win32.cpp (Windows) und file_posix.cpp (macOS).
#include "core/file.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdio>
#include <memory>
#include <stdexcept>

namespace sacred {

#ifdef _WIN32

namespace {

// Empty when flags contain MB_ERR_INVALID_CHARS and the bytes are not valid in the code page.
std::wstring to_wide(const std::string& bytes, UINT code_page, DWORD flags) {
    const int n = MultiByteToWideChar(code_page, flags, bytes.data(), int(bytes.size()), nullptr, 0);
    std::wstring out(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(code_page, flags, bytes.data(), int(bytes.size()), &out[0], n);
    return out;
}

}  // namespace

std::wstring widen(const std::string& utf8) {
    return to_wide(utf8, CP_UTF8, 0);
}

std::string narrow(const std::wstring& text) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::FILE* open_file(const std::string& path, const char* mode) {
    return _wfopen(widen(native_path(path)).c_str(), widen(mode).c_str());
}

std::string utf8_or_ansi(const std::string& text) {
    if (text.empty() || !to_wide(text, CP_UTF8, MB_ERR_INVALID_CHARS).empty()) return text;
    return narrow(to_wide(text, CP_ACP, 0));
}

#else

std::FILE* open_file(const std::string& path, const char* mode) {
    return std::fopen(native_path(path).c_str(), mode);
}

std::string utf8_or_ansi(const std::string& text) {
    return text;
}

#endif

std::vector<uint8_t> read_file(const std::string& path) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(open_file(path, "rb"), &std::fclose);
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
    std::unique_ptr<FILE, int (*)(FILE*)> f(open_file(path, "wb"), &std::fclose);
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
