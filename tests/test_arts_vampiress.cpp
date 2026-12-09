// Vampirin: Wandlung, Beherrschung, Sturm, Bisse, Klauensprung, Todeskuss und die Regel von Tag und Nacht
// (engine/game/arts_vampiress.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_vampiress) {
    ArtFixture f(game_dir, 6);
    check(f.ch().arts().size() == 2, "neues Spiel: 1022 und 1023, gefunden " + std::to_string(f.ch().arts().size()));
    f.arts().learn_all();
    for (const int id : {1022, 1023, 1024, 1025, 1028, 1029, 1030, 1031, 1032, 1033})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));

    // Am Tag gehen die Nachtkünste nicht, die Wandlung öffnet sie.
    uint32_t gob = f.goblin(1);
    check(!f.arts().night_form(), "am Tag keine Nachtform");
    check(f.make(1030, gob) == game::ArtOrder::Refused, "1030: Blutbiss am Tag abgelehnt");
    check(f.make(1038, gob) == game::ArtOrder::Refused, "1038: Kralle am Tag abgelehnt (0x51D840)");
    check(started(f.make(1024, gob)), "1024: Beherrschung am Tag");
    check(started(f.make(1022, 0)) && f.arts().night_form() && f.arts().effect_left(1022) > 20,
          "1022: Wandlung gibt die Nachtform für 24 + 6 L Sekunden");
    check(f.make(1022, 0) == game::ArtOrder::Refused, "1022: nicht in der Nachtform");
    check(f.make(1024, gob) == game::ArtOrder::Refused, "1024: die Tagesform geht nachts nicht");
    check(started(f.make(1023, 0)) && !f.arts().night_form(), "1023: zurück in die Tagesform");

    auto night = [&f]() {
        again(f);
        f.make(1022, 0);
    };
    night();
    gob = f.goblin(1);
    check(started(f.make(1030, gob)) && f.arts().strikes() == 1 && f.lost(gob) > 0,
          "1030: Blutbiss in der Nachtform, Schaden " + std::to_string(f.lost(gob)));
    check(f.arts().held_left(gob) > 1.0, "1030: das Ziel steht");

    night();
    gob = f.goblin(2);
    check(started(f.make(1025, gob)) && f.arts().held_left(gob) > 10,
          "1025: Beherrschung " + num(f.arts().held_left(gob)));

    night();
    const double x0 = f.hero().x;
    check(started(f.make(1029, 0)), "1029: Sturm");
    check(f.hero().x - x0 > 40, "1029: sie steht am Punkt, " + num(f.hero().x - x0));

    night();
    gob = f.goblin(1);
    check(started(f.make(1031, gob)) && f.arts().converted(gob), "1031: Meisterbiss macht den Goblin zum Freund");

    night();
    gob = f.goblin(3);
    check(started(f.make(1032, gob)) && f.arts().strikes() >= 1,
          "1032: Klauensprung trifft, Schläge " + std::to_string(f.arts().strikes()));

    night();
    gob = f.goblin(1);
    check(started(f.make(1033, gob)), "1033: Todeskuss");
    f.run(4.0);
    check(f.lost(gob) > 0, "1033: der Fluch blutet, Schaden " + std::to_string(f.lost(gob)));
}
