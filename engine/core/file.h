#pragma once
// Short names for re/file.h. Reads go through native_path: the GOG data spells names as Windows forgives it.
#include <re/file.h>
#include "core/bytes.h"
namespace sacred {
using re::RandomAccessFile;
constexpr bool kOnlyFiles = false, kOnlyFolders = true, kReplaceExisting = true;  // for re::list_dir, re::copy_file
// clang-format off
inline std::string path_join(const std::string& a, const std::string& b) { return re::join_path(a, b); }
inline bool file_exists(const std::string& p) { return re::file_exists(re::native_path(p)); }
inline std::vector<uint8_t> read_file(const std::string& p) { return re::load_file(re::native_path(p)); }
inline void write_file(const std::string& p, const std::vector<uint8_t>& data) {
    if (!re::write_file(re::native_path(p), data)) throw std::runtime_error("Datei nicht schreibbar: " + p); }
// clang-format on
}  // namespace sacred
