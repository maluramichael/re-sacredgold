#pragma once
// Hintergrundmodus für Testläufe, während jemand am Rechner arbeitet oder spielt (Michael, 05.12.2026):
// Fenster öffnen sich hinter allen anderen und ohne Fokus, kein Vollbild, kein Ton (DirectSound und Filmton aus).
// Ein: Umgebungsvariable SACRED_BACKGROUND=1 oder Option -background (app setzt dann die Variable).
#include <cstdlib>
#include <cstring>

namespace sacred {

inline bool background_mode() {
    const char* v = std::getenv("SACRED_BACKGROUND");
    return v && *v && std::strcmp(v, "0") != 0;
}

}  // namespace sacred
