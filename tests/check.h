#pragma once
// Testrahmen aus dem gemeinsamen Code (common/include/re/test.h, main() in common/src/test_main.cpp) unter den Namen
// dieses Projekts: Jede tests/test_*.cpp registriert Fälle mit SACRED_TEST(name) { ... } und prüft mit
// check(bedingung, text). SACRED_TEST_DATA(name) für Fälle, die die Spieldaten brauchen (übersprungen, wenn
// <spielverzeichnis>/PAK/texture.pak fehlt). tools/progress.py --backfill sucht diese beiden Makronamen.
// Jeder Fall muss zweimal hintereinander laufen können (Leckprüfung, tools/check.ps1 -Only leak).
#include "re/test.h"

#define SACRED_TEST(name) RE_TEST(name)
#define SACRED_TEST_DATA(name) RE_TEST_DATA(name)

namespace sacred::test {

using re::test::check;
using re::test::progress;

}  // namespace sacred::test
