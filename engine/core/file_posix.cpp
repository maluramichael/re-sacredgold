// POSIX-Teil von core/file.h (macOS): Dateisystem über stat, opendir und pread. Gegenstück für Windows: file_win32.cpp.
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include <re/ci_path.h>

#include "core/file.h"

namespace sacred {

bool file_exists(const std::string& path) {
    struct stat st;
    return ::stat(native_path(path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool directory_exists(const std::string& path) {
    struct stat st;
    return ::stat(native_path(path).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a.back() == '/' || a.back() == '\\') return a + b;
    return a + "/" + b;
}

std::string native_path(std::string path) {
    // The GOG data spells names as Windows forgives it (mp3/X.MP3 for "mp3/X.mp3").
    return re::ci_path(std::move(path));
}

std::string exe_directory() {
    char buf[PATH_MAX] = {};
#ifdef __APPLE__
    uint32_t n = sizeof(buf);
    if (_NSGetExecutablePath(buf, &n) != 0) return ".";
    char real[PATH_MAX] = {};
    if (::realpath(buf, real)) std::snprintf(buf, sizeof(buf), "%s", real);
#else
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    buf[n] = 0;
#endif
    const std::string p(buf);
    const size_t cut = p.find_last_of('/');
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::vector<DirEntry> list_directory(const std::string& dir) {
    std::vector<DirEntry> out;
    DIR* d = ::opendir(native_path(dir).c_str());
    if (!d) return out;
    while (const dirent* e = ::readdir(d)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        bool is_dir = e->d_type == DT_DIR;
        if (e->d_type == DT_UNKNOWN || e->d_type == DT_LNK) is_dir = directory_exists(path_join(dir, name));
        out.push_back({name, is_dir});
    }
    ::closedir(d);
    return out;
}

bool make_directory(const std::string& path) {
    return ::mkdir(native_path(path).c_str(), 0777) == 0 || errno == EEXIST;
}

bool remove_file(const std::string& path) {
    return ::unlink(native_path(path).c_str()) == 0;
}

bool remove_directory(const std::string& path) {
    return ::rmdir(native_path(path).c_str()) == 0;
}

bool copy_file(const std::string& from, const std::string& to) {
    try {
        write_file(to, read_file(from));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool replace_file(const std::string& from, const std::string& to) {
    return ::rename(native_path(from).c_str(), native_path(to).c_str()) == 0;  // ersetzt ein vorhandenes Ziel
}

std::string temp_directory() {
    const char* t = std::getenv("TMPDIR");
    std::string p = t && *t ? t : "/tmp";
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
}

RandomAccessFile::RandomAccessFile(const std::string& path) : path_(path) {
    const int fd = ::open(native_path(path).c_str(), O_RDONLY);
    if (fd < 0) throw std::runtime_error("Datei nicht lesbar: " + path);
    struct stat st;
    if (::fstat(fd, &st) != 0) {
        ::close(fd);
        throw std::runtime_error("Dateigröße unbekannt: " + path);
    }
    file_ = reinterpret_cast<void*>(static_cast<intptr_t>(fd) + 1);  // 0 bleibt "nicht offen"
    size_ = static_cast<uint64_t>(st.st_size);
}

RandomAccessFile::~RandomAccessFile() {
    if (file_) ::close(static_cast<int>(reinterpret_cast<intptr_t>(file_) - 1));
}

void RandomAccessFile::read_at(uint64_t offset, void* dst, size_t count) const {
    if (offset > size_ || count > size_ - offset) throw std::runtime_error("Lesen hinter dem Dateiende: " + path_);
    const int fd = static_cast<int>(reinterpret_cast<intptr_t>(file_) - 1);
    uint8_t* out = static_cast<uint8_t*>(dst);
    size_t done = 0;
    while (done < count) {
        const ssize_t n = ::pread(fd, out + done, count - done, static_cast<off_t>(offset + done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error("Datei nicht vollständig gelesen: " + path_);
        done += static_cast<size_t>(n);
    }
}

}  // namespace sacred
