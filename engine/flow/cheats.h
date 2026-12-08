#pragma once
// Cheats zum schnellen Weiterkommen beim Ausprobieren (Launcher, Reiter Try). Im Original-Modus aus; der Beweislauf
// des Autopiloten nutzt sie nicht.
#include <cstdlib>

namespace sacred {

struct Cheats {
    bool kill = false;   // jeder Schlag des Helden tötet
    bool god = false;    // der Held stirbt nicht
    double speed = 1.0;  // Faktor auf das Lauftempo, 1 bis 10
    bool arts = false;   // alle Kampfkünste der Klasse auf Stufe 1 (game/arts.h)
    bool any() const { return kill || god || arts || speed != 1.0; }
};

inline Cheats parse_cheats(bool kill, bool god, const char* speed) {
    Cheats c;
    c.kill = kill;
    c.god = god;
    const double v = speed ? std::atof(speed) : 1.0;
    if (v >= 1.0) c.speed = v > 10.0 ? 10.0 : v;
    return c;
}

}  // namespace sacred
