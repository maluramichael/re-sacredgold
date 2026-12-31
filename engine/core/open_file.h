#pragma once
// UTF-8 paths for the calls that anvil has no public function for: std::fopen and the W functions of Win32.
#include <cstdio>
#include <string>

#include <re/file.h>
#include <re/os.h>

namespace sacred {

#ifdef _WIN32
inline std::wstring widen(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring out(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), &out[0], n);
    return out;
}
#endif

// std::fopen, nullptr if the file does not open.
// NOLINTBEGIN(cppcoreguidelines-owning-memory): std::fopen for UTF-8 paths, the caller owns the handle like there
inline std::FILE* open_file(const std::string& path, const char* mode) {
#ifdef _WIN32
    return _wfopen(widen(path).c_str(), widen(mode).c_str());
#else
    return std::fopen(re::native_path(path).c_str(), mode);
#endif
}
// NOLINTEND(cppcoreguidelines-owning-memory)

}  // namespace sacred
