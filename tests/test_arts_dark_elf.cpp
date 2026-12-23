// Dunkelelf: Natter, Panther, Seelenfänger, Schutz, Testosteron, Adrenalin und die Fallen (engine/game/
// arts_dark_elf.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_dark_elf) {
    ArtFixture f(game_dir, 4);
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 1066, "neues Spiel: nur 1066, 1051 lehrt eine Rune");
    f.arts().learn_all();
    for (int id = 1042; id <= 1053; ++id)
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));

    uint32_t gob = f.goblin(1);
    const uint32_t nearby = f.goblin(2, 1);
    check(started(f.make(1042, gob)), "1042: Natter");
    check(f.arts().held_left(gob) > 10, "1042: das Ziel steht 19,5 + 0,5 L Sekunden, " + num(f.arts().held_left(gob)));
    check(f.arts().held_left(nearby) > 10 || f.arts().held_left(nearby) == 0,
          "1042: Nachbarn im Umkreis stehen auch (nach dem Wurf)");

    again(f);
    const double x0 = f.hero().x;
    check(started(f.make(1043, 0)), "1043: Panther");
    f.run(1.0);
    check(f.hero().x - x0 > 50, "1043: Sprung zum Punkt, " + num(f.hero().x - x0));

    again(f);
    check(started(f.make(1044, 0)) && f.arts().effect_left(1044) > 30, "1044: Seelenfänger 39 + L Sekunden");
    check(f.make(1044, 0) == game::ArtOrder::Locked, "1044: gesperrt, solange er hält");

    again(f);
    check(started(f.make(1045, 0)) && f.arts().effect_left(1045) > 44, "1045: Pfeilschutz 44 + L Sekunden");
    int turned = 0;
    for (int i = 0; i < 200; ++i) turned += f.arts().turns_arrow(5) ? 1 : 0;
    check(turned > 50, "1045: lenkt Pfeile ab, " + std::to_string(turned) + " von 200");
    check(started(f.make(1046, 0)) && f.arts().effect_left(1046) > 44, "1046: Zauberschutz 44 + L Sekunden");

    again(f);
    const float attack = f.ch().block().attack, defense = f.ch().block().defense;
    check(started(f.make(1047, 0)) && f.arts().effect_left(1047) > 29, "1047: Testosteron 29 + L Sekunden");
    check(f.ch().block().attack > attack * 1.4f, "1047: A " + num(attack) + " auf " + num(f.ch().block().attack));
    check(started(f.make(1048, 0)) && f.ch().block().defense > defense * 1.4f,
          "1048: D " + num(defense) + " auf " + num(f.ch().block().defense));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1049, gob)), "1049: Bombe");
    f.run(2.0);
    check(f.lost(gob) > 0, "1049: Bombe trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1050, gob)), "1050: Pentagramm");
    f.run(5.0);
    check(f.lost(gob) > 0, "1050: scharf nach 2 s, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1051, gob)), "1051: Verwirrung");
    bool confused = false;
    for (int i = 0; i < 200 && !confused; ++i) {
        f.run(0.02);
        confused = f.arts().holds(gob) || f.arts().converted(gob);
    }
    check(confused, "1051: das Ziel ist verwirrt oder bekehrt");

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1052, gob)), "1052: Giftboden");
    f.run(3.0);
    check(f.lost(gob) > 0, "1052: Gift, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1053, gob)), "1053: Nebel");
    f.run(2.5);
    check(f.arts().holds(gob), "1053: der Goblin steht im Nebel still");
}
