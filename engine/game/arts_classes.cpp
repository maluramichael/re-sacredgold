// Verteiler der Künste der Klassen (#3708): Nachschlagen der Bewegungen und der Aufruf der Abläufe in
// game/arts_<klasse>.cpp. Hier steht keine Kunst selbst, nur die Bewegungsplätze und Anteile der Zauber.
#include "game/arts_classes.h"

#include <algorithm>
#include <initializer_list>

#include "game/arts.h"

namespace sacred::game {
namespace {

bool listed(int id, std::initializer_list<int> ids) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// Bewegungsplatz eines Zaubers auf den Füßen (0x522030, OpenSacred arts.md "The spells' cast"; 154 sonst).
int spell_clip_slot(int id) {
    if (listed(id, {1, 2, 4, 16, 18, 27, 35})) return 163;
    if (listed(id, {3, 8, 14, 42})) return 160;
    if (listed(id, {5, 29, 33, 37, 41, 58, 59, 61, 64, 65})) return 155;
    if (id == 6) return 164;
    if (listed(id, {7, 12, 36})) return 161;
    if (listed(id, {11, 55})) return 156;
    if (listed(id, {13, 28, 40, 56, 66})) return 158;
    if (listed(id, {17, 20, 21, 22, 25, 26, 30, 31, 32, 34})) return 157;
    if (listed(id, {19, 39})) return 159;
    if (listed(id, {24, 38})) return 162;
    return id == 49 ? 144 : id == 50 ? 145 : id == 53 ? 84 : 154;
}

// Anteil der Bewegung, der noch aussteht, wenn der Zauber wirkt (0x521D60, Tabelle 0x521F04).
double spell_clip_share(int id) {
    if (id == 1) return 1.0;
    if (listed(id, {3, 42, 43, 57})) return 0.9;
    if (listed(id, {14, 35, 37, 39, 40})) return 0.8;
    if (id == 50) return 0.78;
    if (id == 34) return 0.73;
    if (listed(id, {11, 24, 38})) return 0.7;
    if (listed(id, {5, 29, 52, 53})) return 0.66;
    if (listed(id, {15, 33})) return 0.65;
    if (id == 49) return 0.64;
    if (listed(id, {6, 23})) return 0.6;
    if (listed(id, {2, 4, 16, 18, 19, 27})) return 0.56;
    if (listed(id, {7, 8, 12, 13, 26, 28, 41, 55, 56, 58, 61, 63, 64, 65, 66, 67, 72})) return 0.5;
    if (id == 69) return 0.44;
    if (listed(id, {59, 60, 71})) return 0.2;
    if (id == 62) return 0.1;
    if (id == 70) return 0.95;
    return 0.35;  // 17, 20, 21, 22, 25, 30, 31, 32, 36
}

}  // namespace

bool class_motion(int id, int weapon_class, ArtMotion& m) {
    m = ArtMotion();
    const bool known = gladiator_motion(id, weapon_class, m) || mage_motion(id, weapon_class, m) ||
                       dark_elf_motion(id, weapon_class, m) || wood_elf_motion(id, weapon_class, m) ||
                       dwarf_motion(id, weapon_class, m) || daemon_motion(id, weapon_class, m) ||
                       vampiress_motion(id, weapon_class, m);
    if (known && m.style == ArtStyle::Spell) {
        m.slot = spell_clip_slot(id);
        m.share = spell_clip_share(id);
    }
    return known;
}

ArtOrder HeroArts::may_make_special(uint16_t id, const Creature* t) const {
    for (const ArtOrder o :
         {may_make_gladiator(id, t), may_make_mage(id, t), may_make_dark_elf(id, t), may_make_wood_elf(id, t),
          may_make_dwarf(id, t), may_make_daemon(id, t), may_make_vampiress(id, t)})
        if (o != ArtOrder::Started) return o;
    return ArtOrder::Started;
}

void HeroArts::run_special(double u, bool end) {
    if (run_gladiator(u, end) || run_dark_elf(u, end) || run_wood_elf(u, end) || run_dwarf(u, end) ||
        run_daemon(u, end) || run_vampiress(u, end))
        return;
    action_.acted = end;  // unbekannte Kunst: nur die Bewegung
}

bool HeroArts::cast_special() {
    return cast_mage() || cast_wood_elf() || cast_dwarf() || cast_daemon();
}

void HeroArts::tick_special(double dt, bool /*world_tick*/) {
    tick_gladiator();
    tick_mage(dt);
    tick_dark_elf();
    tick_wood_elf(dt);
    tick_dwarf();
    tick_frenzy(dt);
    tick_daemon(dt);
    tick_vampiress(dt);
    tick_summons();
}

}  // namespace sacred::game
