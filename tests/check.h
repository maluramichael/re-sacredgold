#pragma once
// Testrahmen aus dem gemeinsamen Code (anvil include/re/test.h, main() in anvil src/test_main.cpp) unter den Namen
// dieses Projekts: Jede tests/test_*.cpp registriert Fälle mit SACRED_TEST(name) { ... } und prüft mit
// check(bedingung, text). SACRED_TEST_DATA(name) für Fälle, die die Spieldaten brauchen (übersprungen, wenn
// <spielverzeichnis>/PAK/texture.pak fehlt). tools/progress.py --backfill sucht diese beiden Makronamen.
// Jeder Fall muss zweimal hintereinander laufen können (Leckprüfung, tools/check.py --only leak).
#include "re/os.h"
#include "re/test.h"

#include <cstdlib>
#include <string>

#define SACRED_TEST(name) RE_TEST(name)
#define SACRED_TEST_DATA(name) RE_TEST_DATA(name)

namespace sacred::test {

using re::test::check;
using re::test::progress;

}  // namespace sacred::test

namespace sacred {

// The folder for temporary files, without a trailing separator. anvil has none and only the tests need it.
inline std::string temp_directory() {
#ifdef _WIN32
    wchar_t wide[MAX_PATH] = {};
    const DWORD n = GetTempPathW(MAX_PATH, wide);
    char utf8[MAX_PATH * 3] = {};
    std::string p(utf8,
                  size_t(WideCharToMultiByte(CP_UTF8, 0, wide, int(n), utf8, int(sizeof utf8), nullptr, nullptr)));
#else
    const char* t = std::getenv("TMPDIR");
    std::string p = t && *t ? t : "/tmp";
#endif
    while (p.size() > 1 && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    return p;
}

}  // namespace sacred
