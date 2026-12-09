// Verteiler der Künste der Klassen (#3708): Nachschlagen der Bewegungen und der Aufruf der Abläufe in
// game/arts_<klasse>.cpp. Hier steht keine Kunst selbst.
#include "game/arts_classes.h"

#include "game/arts.h"

namespace sacred::game {

bool class_motion(int id, int weapon_class, ArtMotion& m) {
    m = ArtMotion();
    return gladiator_motion(id, weapon_class, m);
}

ArtOrder HeroArts::may_make_special(uint16_t id, const Creature* t) const {
    return may_make_gladiator(id, t);
}

void HeroArts::run_special(double u, bool end) {
    if (run_gladiator(u, end)) return;
    action_.acted = end;  // unbekannte Kunst: nur die Bewegung
}

bool HeroArts::cast_special() {
    return false;
}

void HeroArts::tick_special(double /*dt*/, bool /*world_tick*/) {
    tick_gladiator();
}

}  // namespace sacred::game
