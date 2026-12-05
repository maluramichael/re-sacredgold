#pragma once
// Hintergrundmodus für Testläufe, während jemand am Rechner arbeitet oder spielt:
// Fenster öffnen sich minimiert und ohne Fokus (gezeichnet wird trotzdem), kein Vollbild, kein Ton (DirectSound und
// Filmton aus).
// Ein: Umgebungsvariable SACRED_BACKGROUND=1 oder Option -background (app setzt dann die Variable).
#include <cstdlib>
#include <cstring>

namespace sacred {

inline bool background_mode() {
    const char* v = std::getenv("SACRED_BACKGROUND");
    return v && *v && std::strcmp(v, "0") != 0;
}

}  // namespace sacred
