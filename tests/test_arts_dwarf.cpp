// Zwerg: Gier, Minen, Eingraben, Abschlag, Wucht, Kriegsrausch, die Kanonenkünste und Kriegsschrei (engine/game/
// arts_dwarf.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_dwarf) {
    ArtFixture f(game_dir, 8);
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 1080, "neues Spiel: nur 1080, Zauber 55 lehrt eine Rune");
    f.arts().learn_all();
    for (const int id : {55, 56, 57, 1082, 1083, 1084, 1085, 1086, 1087, 1089})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));

    const float defense = f.ch().block().defense;
    check(started(f.make(55, 0)) && f.arts().effect_left(55) > 15 && f.ch().block().defense < defense,
          "55: Gier teilt D, " + num(defense) + " auf " + num(f.ch().block().defense));

    again(f);
    check(started(f.make(57, 0)) && f.arts().effect_left(57) > 5, "57: Eingraben");
    check(f.ch().block().defense > defense * 1.2f, "57: D steigt auf " + num(f.ch().block().defense));

    again(f);
    f.arts().reset();
    check(started(f.make(56, 0)), "56: Tellerminen");
    for (int i = 0; i < 3; ++i) {  // eine Mine nur, wo im Umkreis 50 keine liegt: der Held geht weiter
        f.s->game().move_hero(f.hero().x + 90.0, f.hero().y);
        f.run(1.0);
    }
    check(rings(f) >= 2, "56: Minen liegen, " + std::to_string(rings(f)));
    const uint32_t nearby = f.goblin(1);
    f.run(3.0);
    check(f.lost(nearby) > 0, "56: eine Mine geht unter dem Goblin hoch, Schaden " + std::to_string(f.lost(nearby)));

    again(f);
    check(started(f.make(1082, 0)) && f.arts().effect_left(1082) > 35, "1082: Abschlag 39 + L Sekunden");
    check(f.arts().berserk_factor() >= 1.0f, "1082: Wutanfall wirkt");
    check(f.make(1089, 0) != game::ArtOrder::Refused && f.arts().effect_left(1089) > 20, "1089: Kriegsschrei");

    again(f);
    uint32_t gob = f.goblin(3);
    check(started(f.make(1085, gob)), "1085: Flammenwerfer");
    f.run(4.0);
    check(f.lost(gob) > 0, "1085: Flammen brennen, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1086, gob)), "1086: Mörser");
    f.run(2.0);
    check(f.lost(gob) > 0, "1086: die Granate trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1087, gob)), "1087: Kanone");
    check(f.lost(gob) > 0, "1087: der Schuss trifft, Schaden " + std::to_string(f.lost(gob)));

    // Mit der Zweihandwaffe gehen 1083 und 1084, mit dem Hammer nicht.
    again(f);
    gob = f.goblin(1);
    check(f.make(1083, gob) == game::ArtOrder::Refused, "1083: nicht mit der Waffe der Vorlage");
    game::HeroInventory& inv = f.ch().inventory();
    inv.unequip_to_backpack(13);
    inv.add_equipped(game::make_inventory_item(f.s->data(), 1738), 13);
    f.ch().set_difficulty(rules::Difficulty::Bronze);  // rechnet die Werte neu
    f.run(0.5);
    const int wc = f.combat().hero().weapon_class;
    std::printf("     Waffenklasse nach der Axt 1738: %d\n", wc);
    if (wc == 2 || wc == 3) {
        again(f);
        gob = f.goblin(1);
        check(started(f.make(1083, gob)) && f.arts().strikes() > 0,
              "1083: Wucht trifft, Schläge " + std::to_string(f.arts().strikes()) + ", Schaden " +
                  std::to_string(f.lost(gob)) + ", Zwerg-A " + num(f.ch().block().attack));
        check(f.arts().held_left(gob) > 0.3, "1083: das Ziel ist betäubt, " + num(f.arts().held_left(gob)));
        again(f);
        gob = f.goblin(1);
        check(started(f.make(1084, gob)) && f.arts().strikes() > 0,
              "1084: Kriegsrausch schlägt zu, Schaden " + std::to_string(f.lost(gob)));
    }
}
