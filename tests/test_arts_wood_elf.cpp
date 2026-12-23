// Waldelfe: Pfeile 1004, 1007, 1008, Multipfeil 1005, Verwandlung, Tarnung, Dornen, Käfig und Seelen (engine/game/
// arts_wood_elf.cpp).
#include "art_fixture.h"
#include "gamedata/sound_profiles.h"

namespace {

void check_learned(ArtFixture& f) {
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 1062, "neues Spiel: nur 1062, Zauber 42 lehrt eine Rune");
    f.arts().learn_all();
    for (const int id : {1004, 1005, 1007, 1008, 36, 38, 39, 40, 41})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));
    check(game::find_art(f.ch(), 3) != nullptr && game::find_art(f.ch(), 1006) != nullptr &&
              game::art_style(3) == game::ArtStyle::Spell && game::art_style(1006) == game::ArtStyle::Special,
          "3 (Einhorn) und 1006 (Spinnenpfeil) sind gelernt und umgesetzt");
}

// Die gerufenen Typen haben Satz und Modell (sie werden gezeichnet).
void check_summoned_types(ArtFixture& f) {
    for (const int type : {71, 72, 588, 594, 595, 596}) {
        const game::ActorType& at = f.s->types().get(type);
        std::printf("     Typ %d: Modell \"%s\", Satz %d, Textur %u, Größe %u\n", type, at.model.c_str(),
                    at.has_record ? 1 : 0, at.texture, at.hit_size);
        check(at.used && !at.model.empty() && at.has_record, "Typ " + std::to_string(type) + " hat Modell und Satz");
        check(f.models->preload(at.model, 0.0), "Typ " + std::to_string(type) + ": das Modell " + at.model + " lädt");
    }
}

void check_arrows(ArtFixture& f, bool bow) {
    const uint32_t gob = f.goblin(3);
    if (!bow) {
        check(f.make(1004, gob) == game::ArtOrder::Refused, "1004: ohne Bogen nichts");
        return;
    }
    // Harter Schlag mit Bogen (1062): schießt aus der Ferne, der Held geht nicht heran.
    const uint32_t distant = f.goblin(8);
    const game::ArtOrder hh = f.make(1062, distant);
    f.run(3.0);
    check(hh == game::ArtOrder::Started && f.arts().strikes() > 0,
          "1062 mit Bogen: Pfeil aus dem Stand (Schläge " + std::to_string(f.arts().strikes()) + ")");
    for (const int id : {1004, 1007, 1008}) {
        f.heal(gob);
        const game::ArtOrder o = f.make(id, gob);
        f.run(3.0);
        check(started(o) && f.arts().strikes() > 0, std::to_string(id) + ": Pfeil trifft (Schläge " +
                                                        std::to_string(f.arts().strikes()) + ", Schaden " +
                                                        std::to_string(f.lost(gob)) + ")");
    }
}

// Die Spinnen vom Typ 71 stehen auf der Seite des Helden, nicht angreifbar, mit der Stufe min(5 L, Heldenstufe).
void check_spiders_friendly(ArtFixture& f, const std::vector<uint32_t>& sp) {
    bool all_71 = !sp.empty(), friendly = !sp.empty();
    for (const uint32_t id : sp) {
        const game::Creature* c = f.creature(id);
        const game::CreatureFight* sf = f.combat().fight(id);
        all_71 = all_71 && c && c->type == 71 && sf && sf->level == (std::min)(25, f.combat().hero_level());
        friendly = friendly && c && !c->hostile && !f.combat().attackable(id);
    }
    check(all_71, "1006: Typ 71, Stufe min(5 L, Heldenstufe) " + std::to_string(f.combat().hero_level()));
    check(friendly, "1006: auf der Seite des Helden, nicht angreifbar");
}

// Spinnenpfeil 1006 (OpenSacred): kein Schlag, ⌊(10 + 130 L) / (50 + 20 L)⌋ Spinnen (Typ 71) der Stufe min(5 L, M)
// um das Ziel, 15 s lang, sie greifen es an.
void check_spider_arrow(ArtFixture& f, bool bow) {
    again(f);
    if (!bow) return;
    for (HeroArt& a : f.ch().mutable_arts())
        if (a.id == 1006) a.level = 5;
    f.arts().make(1006, 0, 0, 0, 0);  // rechnet die Zeiten der neuen Stufe, bevor sie bereit gemacht wird
    const uint32_t gob = f.goblin(3);
    const game::ArtOrder o = f.make(1006, gob);
    f.run(1.0);
    const std::vector<uint32_t> sp = f.arts().summoned(1006);
    check(started(o) && f.arts().strikes() == 0, std::string("1006: der Pfeil trifft ohne Schlag (") +
                                                     game::art_order_name(o) + ", Schläge " +
                                                     std::to_string(f.arts().strikes()) + ")");
    check(sp.size() == 4, "1006: auf Stufe 5 vier Spinnen (" + std::to_string(sp.size()) + ")");
    check_spiders_friendly(f, sp);
    f.run(6.0);
    check(f.lost(gob) > 0, "1006: die Spinnen greifen das Ziel an, Schaden " + std::to_string(f.lost(gob)));
    f.run(10.0);
    check(f.arts().summoned(1006).empty(), "1006: nach 15 s sind die Spinnen tot");
}

// Das Einhorn greift den Feind an, der den Helden angreift; ein zweites ersetzt es (eines zugleich).
void check_unicorn_follows(ArtFixture& f, uint32_t unicorn) {
    const game::Creature* c = f.creature(unicorn);
    const game::CreatureFight* uf = f.combat().fight(unicorn);
    check(c && c->type == 72 && c->follows() && uf && uf->level == 5 && uf->health > 0,
          "3: Typ 72, Gefolge, Stufe 5, Leben " + std::to_string(uf ? uf->health : -1));
    check(!f.combat().attackable(unicorn), "3: das Einhorn ist nicht angreifbar");
    const uint32_t gob = f.goblin(3);
    f.combat().script_attack(gob, 0);
    f.run(6.0);
    check(f.lost(gob) > 0, "3: das Einhorn hilft gegen den Feind des Helden, Schaden " + std::to_string(f.lost(gob)));
    check(started(f.make(3, 0)), "3: ein zweites Mal");
    f.run(2.0);
    const std::vector<uint32_t> again_uni = f.arts().summoned(3);
    const game::CreatureFight* old = f.combat().fight(unicorn);
    check(again_uni.size() == 1 && again_uni[0] != unicorn && old && old->health <= 0,
          "3: eines zugleich, das alte ist gestorben");
}

// Einhorn 3 (OpenSacred "The Wood Elf's spells"): 1,5 s nach der Tat steht am Punkt ein Einhorn (Typ 72) der
// Stufe 5 L als Gefolge; eines zugleich, ein neues lässt das alte sterben.
void check_unicorn(ArtFixture& f) {
    again(f);
    check(started(f.make(3, 0)), "3: Einhorn befohlen");
    f.run(2.0);
    const std::vector<uint32_t> uni = f.arts().summoned(3);
    check(uni.size() == 1, "3: ein Einhorn steht da");
    if (uni.size() == 1) check_unicorn_follows(f, uni[0]);
}

void check_nature_spells(ArtFixture& f) {
    again(f);
    check(started(f.make(1005, 0)) && f.arts().effect_left(1005) > 15, "1005: Multipfeil 20 s");
    check(f.make(1005, 0) == game::ArtOrder::Locked, "1005: gesperrt, solange er hält");

    again(f);
    uint32_t gob = f.goblin(2);
    check(started(f.make(36, 0)) && f.arts().held_left(gob) > 10,
          "36: der Goblin im Umkreis 179 ist verwandelt, steht " + num(f.arts().held_left(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(38, gob)), "38: Tarnung");
    f.run(4.0);
    check(f.lost(gob) > 0, "38: die Blase trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(39, gob)), "39: Dornen");
    f.run(4.0);
    check(f.lost(gob) > 0, "39: die Pflanzen treffen, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(40, gob)) && f.arts().held_left(gob) > 10,
          "40: Pflanzenkäfig hält " + num(f.arts().held_left(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(41, 0)), "41: Verlorene Seelen");
    f.run(6.0);
    check(f.lost(gob) > 0, "41: die Seelen treffen, Schaden " + std::to_string(f.lost(gob)));
}

}  // namespace

SACRED_TEST_DATA(combat_arts_wood_elf) {
    ArtFixture f(game_dir, 5);
    check_learned(f);
    check_summoned_types(f);

    const int wc = f.combat().hero().weapon_class;
    const bool bow = wc == 7 || wc == 12;
    std::printf("     Waffenklasse in der Hand: %d\n", wc);
    check_arrows(f, bow);
    check_spider_arrow(f, bow);
    check_unicorn(f);
    check_nature_spells(f);
}

// Fernkampf (#4012): mit dem Bogen schießt die Waldelfe von ihrem Platz aus, Strg+Klick schießt ohne hinzugehen.
SACRED_TEST_DATA(combat_bow) {
    ArtFixture f(game_dir, 5);
    check(f.combat().hero_ranged(), "die Waldelfe hält den Bogen");
    const uint32_t gob = f.goblin(8);
    const double x = f.hero().x, y = f.hero().y;
    const game::Creature* g = f.creature(gob);
    const double d = std::hypot(g->x - x, g->y - y);
    check(d > 300 && d < 800, "Ziel in Schussweite, außerhalb der Nahkampfreichweite: " + num(d));
    check(f.combat().attack(gob), "Angriff befohlen");
    f.combat().set_held(true);
    f.run(6.0);
    check(f.hero().x == x && f.hero().y == y, "sie bleibt stehen");
    check(f.lost(gob) > 0, "Pfeile treffen, Schaden " + std::to_string(f.lost(gob)));
    const SoundProfileTable sounds = SoundProfileTable::load(std::string(game_dir) + "/PAK/sndProfiles.pak");
    bool shot = false;
    for (const game::CombatEvent& e : f.combat().take_events())
        shot = shot || (e.kind == game::CombatEvent::Kind::Woosh && e.group == 3 && e.profile < sounds.size() &&
                        !sounds[e.profile].variants(3).empty());
    check(shot, "der Schuss klingt nach dem Bogen (Gruppe SHOOT)");
    const game::Combat::HealthRing ring = f.combat().health_ring(gob);
    check(ring.alpha == 255 && ring.frame == 0xff0000u, "Lebensring am getroffenen Gegner, Rahmen rot");
    check(f.combat().health_ring(0).alpha > 0, "Lebensring am kämpfenden Helden");

    again(f);
    const uint32_t distant = f.goblin(8);
    f.combat().set_held(false);
    bool ordered = true;
    for (int i = 0; i < 5; ++i) {  // ein Klick ein Schuss, nicht jeder trifft
        ordered = f.combat().attack_here(0, 0, distant) && ordered;
        f.run(1.5);
    }
    check(ordered, "Strg+Klick auf die Kreatur");
    f.run(3.0);
    check(f.hero().x == x && f.hero().y == y && f.lost(distant) > 0, "Strg+Klick trifft von der Stelle aus");

    f.combat().take_events();
    check(f.combat().attack_here(x + 300.0, y, 0), "Strg+Klick auf den Boden");
    f.run(2.0);
    int shots = 0;
    for (const game::CombatEvent& e : f.combat().take_events())
        shots += e.kind == game::CombatEvent::Kind::Woosh && e.group == 3;
    check(shots == 1 && f.hero().x == x && f.hero().y == y, "ein Schuss in die Luft, ohne zu laufen");
}
