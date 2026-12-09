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
    check(game::art_style(3) == game::ArtStyle::None && game::art_style(1006) == game::ArtStyle::None,
          "3 und 1006 brauchen Gefolge und fehlen noch");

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
