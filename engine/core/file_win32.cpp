// Win32-Teil von core/file.h (Dateisystem über die Windows-API, ab XP). Gegenstück für macOS: file_posix.cpp.
#include <windows.h>

#include <stdexcept>

#include "core/file.h"

namespace sacred {

bool file_exists(const std::string& path) {
    const DWORD a = GetFileAttributesW(widen(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool directory_exists(const std::string& path) {
    const DWORD a = GetFileAttributesW(widen(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    const char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

std::string native_path(std::string path) {
    for (char& c : path)
        if (c == '/') c = '\\';
    return path;
}

std::vector<DirEntry> list_directory(const std::string& dir) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW(widen(path_join(dir, "*")).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::string name = narrow(fd.cFileName);
        if (name == "." || name == "..") continue;
        out.push_back({name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

bool make_directory(const std::string& path) {
    return CreateDirectoryW(widen(path).c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool remove_file(const std::string& path) {
    return DeleteFileW(widen(path).c_str()) != 0;
}

bool remove_directory(const std::string& path) {
    return RemoveDirectoryW(widen(path).c_str()) != 0;
}

bool copy_file(const std::string& from, const std::string& to) {
    return CopyFileW(widen(from).c_str(), widen(to).c_str(), FALSE) != 0;
}

bool replace_file(const std::string& from, const std::string& to) {
    // WRITE_THROUGH: erst zurück, wenn die Umbenennung auf der Platte steht.
    return MoveFileExW(widen(from).c_str(), widen(to).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

std::string temp_directory() {
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = GetTempPathW(MAX_PATH, buf);
    std::string p = narrow(std::wstring(buf, n));
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    return p;
}

std::string exe_directory() {
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const std::string p = narrow(std::wstring(buf, n));
    const size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

RandomAccessFile::RandomAccessFile(const std::string& path) : path_(path) {
    HANDLE file = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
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

}  // namespace sacred
