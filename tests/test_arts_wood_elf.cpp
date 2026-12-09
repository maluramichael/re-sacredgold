// Waldelfe: Pfeile 1004, 1007, 1008, Multipfeil 1005, Verwandlung, Tarnung, Dornen, Käfig und Seelen (engine/game/
// arts_wood_elf.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_wood_elf) {
    ArtFixture f(game_dir, 5);
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 1062, "neues Spiel: nur 1062, Zauber 42 lehrt eine Rune");
    f.arts().learn_all();
    for (const int id : {1004, 1005, 1007, 1008, 36, 38, 39, 40, 41})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));
    check(game::find_art(f.ch(), 3) != nullptr && game::find_art(f.ch(), 1006) != nullptr &&
              game::art_style(3) == game::ArtStyle::Spell && game::art_style(1006) == game::ArtStyle::Special,
          "3 (Einhorn) und 1006 (Spinnenpfeil) sind gelernt und umgesetzt");

    // Die gerufenen Typen haben Satz und Modell (sie werden gezeichnet).
    for (const int type : {71, 72, 588, 594, 595, 596}) {
        const game::ActorType& at = f.s->types().get(type);
        std::printf("     Typ %d: Modell \"%s\", Satz %d, Textur %u, Größe %u\n", type, at.model.c_str(),
                    at.has_record ? 1 : 0, at.texture, at.hit_size);
        check(at.used && !at.model.empty() && at.has_record, "Typ " + std::to_string(type) + " hat Modell und Satz");
        check(f.models->preload(at.model, 0.0), "Typ " + std::to_string(type) + ": das Modell " + at.model + " lädt");
    }

    const int wc = f.combat().hero().weapon_class;
    const bool bow = wc == 7 || wc == 12;
    std::printf("     Waffenklasse in der Hand: %d\n", wc);
    uint32_t gob = f.goblin(3);
    if (bow) {
        for (const int id : {1004, 1007, 1008}) {
            f.heal(gob);
            const game::ArtOrder o = f.make(id, gob);
            f.run(3.0);
            check(started(o) && f.arts().strikes() > 0, std::to_string(id) + ": Pfeil trifft (Schläge " +
                                                            std::to_string(f.arts().strikes()) + ", Schaden " +
                                                            std::to_string(f.lost(gob)) + ")");
        }
    } else {
        check(f.make(1004, gob) == game::ArtOrder::Refused, "1004: ohne Bogen nichts");
    }

    // Spinnenpfeil 1006 (OpenSacred): kein Schlag, ⌊(10 + 130 L) / (50 + 20 L)⌋ Spinnen (Typ 71) der Stufe min(5 L, M)
    // um das Ziel, 15 s lang, sie greifen es an.
    again(f);
    if (bow) {
        for (HeroArt& a : f.ch().mutable_arts())
            if (a.id == 1006) a.level = 5;
        f.arts().make(1006, 0, 0, 0, 0);  // rechnet die Zeiten der neuen Stufe, bevor sie bereit gemacht wird
        gob = f.goblin(3);
        const game::ArtOrder o = f.make(1006, gob);
        f.run(1.0);
        const std::vector<uint32_t> sp = f.arts().summoned(1006);
        check(started(o) && f.arts().strikes() == 0, std::string("1006: der Pfeil trifft ohne Schlag (") +
                                                         game::art_order_name(o) + ", Schläge " +
                                                         std::to_string(f.arts().strikes()) + ")");
        check(sp.size() == 4, "1006: auf Stufe 5 vier Spinnen (" + std::to_string(sp.size()) + ")");
        bool all_71 = !sp.empty(), friendly = !sp.empty();
        for (const uint32_t id : sp) {
            const game::Creature* c = f.creature(id);
            const game::CreatureFight* sf = f.combat().fight(id);
            all_71 = all_71 && c && c->type == 71 && sf && sf->level == (std::min)(25, f.combat().hero_level());
            friendly = friendly && c && !c->hostile && !f.combat().attackable(id);
        }
        check(all_71, "1006: Typ 71, Stufe min(5 L, Heldenstufe) " + std::to_string(f.combat().hero_level()));
        check(friendly, "1006: auf der Seite des Helden, nicht angreifbar");
        f.run(6.0);
        check(f.lost(gob) > 0, "1006: die Spinnen greifen das Ziel an, Schaden " + std::to_string(f.lost(gob)));
        f.run(10.0);
        check(f.arts().summoned(1006).empty(), "1006: nach 15 s sind die Spinnen tot");
    }

    // Einhorn 3 (OpenSacred "The Wood Elf's spells"): 1,5 s nach der Tat steht am Punkt ein Einhorn (Typ 72) der
    // Stufe 5 L als Gefolge; eines zugleich, ein neues lässt das alte sterben.
    again(f);
    check(started(f.make(3, 0)), "3: Einhorn befohlen");
    f.run(2.0);
    std::vector<uint32_t> uni = f.arts().summoned(3);
    check(uni.size() == 1, "3: ein Einhorn steht da");
    if (uni.size() == 1) {
        const game::Creature* c = f.creature(uni[0]);
        const game::CreatureFight* uf = f.combat().fight(uni[0]);
        check(c && c->type == 72 && c->follows() && uf && uf->level == 5 && uf->health > 0,
              "3: Typ 72, Gefolge, Stufe 5, Leben " + std::to_string(uf ? uf->health : -1));
        check(!f.combat().attackable(uni[0]), "3: das Einhorn ist nicht angreifbar");
        // Es greift den Feind an, der den Helden angreift.
        gob = f.goblin(3);
        f.combat().script_attack(gob, 0);
        f.run(6.0);
        check(f.lost(gob) > 0,
              "3: das Einhorn hilft gegen den Feind des Helden, Schaden " + std::to_string(f.lost(gob)));
        check(started(f.make(3, 0)), "3: ein zweites Mal");
        f.run(2.0);
        const std::vector<uint32_t> again_uni = f.arts().summoned(3);
        const game::CreatureFight* old = f.combat().fight(uni[0]);
        check(again_uni.size() == 1 && again_uni[0] != uni[0] && old && old->health <= 0,
              "3: eines zugleich, das alte ist gestorben");
    }

    again(f);
    check(started(f.make(1005, 0)) && f.arts().effect_left(1005) > 15, "1005: Multipfeil 20 s");
    check(f.make(1005, 0) == game::ArtOrder::Locked, "1005: gesperrt, solange er hält");

    again(f);
    gob = f.goblin(2);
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
