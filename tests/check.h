#pragma once
// Minimaler Testrahmen: Jede tests/test_*.cpp registriert Fälle mit SACRED_TEST(name) { ... }
// und prüft mit check(bedingung, text). Fälle bekommen das Spielverzeichnis als Argument.
// SACRED_TEST_DATA(name) für Fälle, die die Spieldaten brauchen: ohne <spielverzeichnis>/PAK/texture.pak
// (GitHub-Build, tools/build-setup.ps1) werden sie übersprungen und als "skipped" gemeldet, nicht als bestanden.
#include <string>
#include <vector>

namespace sacred::test {

using TestFn = void (*)(const std::string& game_dir);

struct Registry {
    struct Entry {
        const char* name;
        TestFn fn;
        bool needs_data;
    };
    static std::vector<Entry>& all() {
        static std::vector<Entry> entries;
        return entries;
    }
};

struct Registrar {
    Registrar(const char* name, TestFn fn, bool needs_data = false) { Registry::all().push_back({name, fn, needs_data}); }
};

void check(bool ok, const std::string& what);

// Fortschrittszahl für tools/progress.py: done von total unter einem festen Schlüssel (z. B. "textures").
// Nur aufrufen, wenn der Fall die Zahl selbst nachgewiesen hat. Wird mit den Ergebnissen aller Fälle nach
// test-results.json neben sacred_test.exe geschrieben (nur bei einem Lauf ohne Filter).
void progress(const std::string& key, long long done, long long total);

}  // namespace sacred::test

#define SACRED_TEST(name)                                                         \
    static void name(const std::string& game_dir);                               \
    static ::sacred::test::Registrar name##_registrar(#name, &name);             \
    static void name([[maybe_unused]] const std::string& game_dir)

#define SACRED_TEST_DATA(name)                                                    \
    static void name(const std::string& game_dir);                               \
    static ::sacred::test::Registrar name##_registrar(#name, &name, true);       \
    static void name([[maybe_unused]] const std::string& game_dir)
