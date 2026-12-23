// Kampfmagier: Phasen, Wasserform, Feuerspirale, Bannkreis, Fegefeuer, Fleischstein, Meteoriten, Wirbelwind,
// Eissplitter, Frostring (engine/game/arts_mage.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_mage) {
    ArtFixture f(game_dir, 3);
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 5, "neues Spiel: nur Feuerball, Reiki lehrt eine Rune");
    f.arts().learn_all();
    for (const int id : {1, 4, 11, 16, 23, 25, 26, 29, 34, 35})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) == game::ArtStyle::Spell,
              "gelernt und umgesetzt: " + std::to_string(id));

    const double x0 = f.hero().x;
    check(started(f.make(1, 0)), "1: Phasen");
    f.run(4.0);
    check(f.hero().x - x0 > 40, "1: der Held steht nach der Verzögerung weiter vorn (" + num(f.hero().x - x0) + ")");

    again(f);
    f.goblin(2);
    check(started(f.make(4, 0)) && f.arts().effect_left(4) > 9, "4: Wasserform");
    f.run(3);
    check(f.arts().unseen() && f.make(4, 0) == game::ArtOrder::Locked, "4: unsichtbar, gesperrt solange sie hält");

    again(f);
    uint32_t gob = f.goblin(2);
    check(started(f.make(11, 0)), "11: Feuerspirale");
    f.run(3);
    check(rings(f) == 5 && f.lost(gob) > 0, "11: fünf Flammen, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(2);
    f.recharge();
    check(started(f.arts().make(16, 0, f.hero().x, f.hero().y, 0)), "16: Bannkreis");
    double distant = 0;  // der Goblin läuft hinaus und kommt zurück, die Zone schickt ihn wieder fort
    for (int i = 0; i < 250; ++i) {
        f.run(0.02);
        const game::Creature* t = f.creature(gob);
        distant = (std::max)(distant, std::hypot(t->x - f.hero().x, t->y - f.hero().y));
    }
    check(distant > 200,
          "16: der Goblin wird aus dem Kreis geschickt (Gelände begrenzt den Weg), größter Abstand " + num(distant));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(23, gob)), "23: Fegefeuer");
    f.run(8);
    check(rings(f) == 1 && f.lost(gob) > 0,
          "23: wandert zum Gegner und trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(25, gob)) && f.arts().held_left(gob) > 10, "25: Fleischstein hält 14 + L Sekunden");

    again(f);
    gob = f.goblin(3);
    for (HeroArt& a : f.ch().mutable_arts())
        if (a.id == 26) a.level = 10;  // sieben Einschläge statt drei
    f.run(0.3);                        // die Zeit der neuen Stufe einrechnen lassen, dann bereit machen
    check(started(f.make(26, gob)), "26: Meteoritenhagel");
    f.run(2);
    check(f.lost(gob) > 0, "26: ein Einschlag trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(29, gob)), "29: Wirbelwind");
    f.run(3);
    check(f.lost(gob) > 0, "29: trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(34, gob)), "34: Eissplitter");
    f.run(3);
    check(f.lost(gob) > 0, "34: trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    check(started(f.make(35, 0)), "35: Frostring");
    check(rings(f) >= 4, "35: Eisberge dort, wo man stehen kann, " + std::to_string(rings(f)));
}
