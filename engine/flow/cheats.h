#pragma once
// Cheats zum schnellen Weiterkommen beim Ausprobieren (Launcher, Reiter Try). Im Original-Modus aus; der Beweislauf
// des Autopiloten nutzt sie nicht. Zwei Wege zum selben Zustand: die Schalter beim Start (-cheat-kill, -cheat-god,
// -cheat-speed, -cheat-arts) und die Reiter Cheats und Teleporter des internen Menüs (ui/internal_menu.h, frei mit
// -cheat-menu), die dieselben Felder umschalten und über CheatCommand Dinge tun (flow/cheat_actions.h).
#include <cstdint>
#include <cstdlib>

namespace sacred {

struct Cheats {
    bool kill = false;    // jeder Schlag des Helden tötet
    bool god = false;     // der Held stirbt nicht
    double speed = 1.0;   // Faktor auf das Lauftempo, 1 bis 10
    bool arts = false;    // alle Kampfkünste der Klasse auf Stufe 1 (game/arts.h)
    bool unseen = false;  // Gegner bemerken den Helden nicht (nur Menü)
    // Die Reiter Cheats, Teleporter und Entwickler des internen Menüs sind frei (-cheat-menu, Launcher; nie im
    // Original-Modus, nie im Autopiloten).
    bool developer = false;
    bool any() const { return kill || god || arts || unseen || speed != 1.0; }
};

inline Cheats parse_cheats(bool kill, bool god, const char* speed) {
    Cheats c;
    c.kill = kill;
    c.god = god;
    const double v = speed ? std::atof(speed) : 1.0;
    if (v >= 1.0) c.speed = v > 10.0 ? 10.0 : v;
    return c;
}

// Was das Menü tun lässt. Schalter (God bis Arts) kehren ihren Zustand um, Speed rückt zum nächsten Tempo, die
// übrigen sind einmalige Handlungen mit value (Gold, Typnummer, Zahl der Punkte).
enum class CheatKind : uint8_t {
    God,
    Kill,
    Unseen,
    Arts,
    Speed,
    Heal,
    Gold,
    Item,
    Level,
    AttributePoints,
    SkillPoints,
    KillInSight,
};

struct CheatCommand {
    CheatKind kind = CheatKind::Heal;
    int64_t value = 0;
};

}  // namespace sacred
