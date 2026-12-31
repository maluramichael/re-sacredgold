#pragma once
// Where the tests find recordings of the original (never in the repo): $SACRED_ORACLE if set, else the native
// recordings in <game>/../oracle-native, and for files that are not there the older ones in <game>/../oracle (walk
// traces). See docs/slice.md.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/file.h"
#include "core/image.h"

namespace sacred::test {

inline std::string oracle_path(const std::string& game_dir, const std::string& rel) {
    const char* env = std::getenv("SACRED_ORACLE");
    if (env && *env) return path_join(env, rel);
    const std::string native = path_join(path_join(game_dir, "../oracle-native"), rel);
    return file_exists(native) || re::dir_exists(re::native_path(native))
               ? native
               : path_join(path_join(game_dir, "../oracle"), rel);
}

// For pictures whose content depends on the run (loading step, position of the novice, numbers of the save): only the
// native recording fits what the test expects, the older one shows another moment. Empty if it is missing; the case
// (`__func__`) is then named as skipped.
inline std::string native_oracle_path(const std::string& game_dir, const std::string& rel, const char* test_case) {
    const char* env = std::getenv("SACRED_ORACLE");
    std::string path = path_join(env && *env ? std::string(env) : path_join(game_dir, "../oracle-native"), rel);
    if (file_exists(path)) return path;
    std::printf("     skipped %s: native recording missing: %s (docs/slice.md)\n", test_case, path.c_str());
    return "";
}

// The saves of the original that the reader tests expect to the digit (calendar minute, position, name of the
// wings): they come from the older recordings, because a native run saves at another moment and rolls another
// item name. $SACRED_ORACLE still wins.
inline std::string oracle_saves_dir(const std::string& game_dir) {
    const char* env = std::getenv("SACRED_ORACLE");
    return path_join(env && *env ? std::string(env) : path_join(game_dir, "../oracle"), "saves");
}

// Largest difference of one colour channel between two pixels.
inline int channel_gap(uint32_t a, uint32_t b) {
    int d = 0;
    for (int k = 0; k < 24; k += 8) d = (std::max)(d, std::abs(int((a >> k) & 0xff) - int((b >> k) & 0xff)));
    return d;
}

// Engine picture and difference picture (red where a channel differs by more than 24) to
// $SACRED_TEST_SHOTS/<name>-engine.bmp and -diff.bmp, if that is set.
inline void dump_shots(const std::string& name, const Image& got, const Image& want) {
    const char* dir = std::getenv("SACRED_TEST_SHOTS");
    if (!dir || !*dir) return;
    save_bmp(path_join(dir, name + "-engine.bmp"), got);
    Image diff = got;
    for (size_t i = 0; i < diff.pixels.size() && i < want.pixels.size(); ++i)
        diff.pixels[i] = channel_gap(got.pixels[i], want.pixels[i]) > 24 ? 0xffff0000u : 0xff000000u;
    save_bmp(path_join(dir, name + "-diff.bmp"), diff);
}

}  // namespace sacred::test
