#pragma once
// Hintergrundmodus für Testläufe, während jemand am Rechner arbeitet oder spielt:
// Fenster öffnen sich minimiert und ohne Fokus (gezeichnet wird trotzdem), kein Vollbild, kein Ton (DirectSound und
// Filmton aus).
// Ein: Umgebungsvariable SACRED_BACKGROUND=1 oder Option -background (app setzt dann die Variable).
// Die Prüfung selbst liegt im gemeinsamen Code (common/include/re/background.h, HANDBUCH.md Abschnitt 27).
#include "re/background.h"

namespace sacred {

inline bool background_mode() {
    return re::background_mode("SACRED_BACKGROUND");
}

}  // namespace sacred
