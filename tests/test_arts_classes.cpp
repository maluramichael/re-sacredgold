// Künste der Klassen im Spiel (engine/game/arts_<klasse>.cpp, docs/module-combat.md "Kampfkünste im Spiel").
#include "art_fixture.h"

// Gladiator: Ehrfurcht, Heldenmut, Klingenblick, Rückenbrecher, Hand Gottes (arts_gladiator.cpp).
namespace {

// 1010: the target hangs at the hand, is thrown in its dying clip and stands up again.
void check_backbreaker(ArtFixture& f) {
    const uint32_t gob = f.goblin(1);
    f.recharge();
    check(started(f.arts().make(1010, gob, f.creature(gob)->x, f.creature(gob)->y, 0)), "1010: Rückenbrecher");
    bool hung = false, spared = false, thrown = false;
    for (int i = 0; i < 900 && f.arts().busy(); ++i) {
        f.run(kDt);
        const game::Creature* c = f.creature(gob);
        if (!c) break;
        hung = hung || (c->pose_slot == 175 && c->lift > 0 && std::hypot(c->x - f.hero().x, c->y - f.hero().y) < 150);
        spared = spared || (hung && f.arts().spares_hero());
        thrown = thrown || (c->pose_slot == 173 && c->lift > 0);
    }
    check(hung, "1010: the target hangs at the hero's hand");
    check(spared, "1010: the Gladiator is spared while he holds it");
    check(thrown, "1010: thrown in its dying clip");
    check(f.lost(gob) > 0 && f.arts().strikes() == 1, "1010: ein Schlag beim Loslassen");
    check(f.remaining(1010) > 0, "1010: Regeneration läuft");
    f.run(12.0);
    const game::Creature* thrown_one = f.creature(gob);
    check(thrown_one && thrown_one->pose_slot == 0 && thrown_one->lift == 0, "1010: it stands up again");
}

}  // namespace

SACRED_TEST_DATA(combat_arts_gladiator) {
    ArtFixture f(game_dir, 2);
    check(f.ch().arts().size() == 1 && f.ch().arts()[0].id == 1059, "neues Spiel: nur 1059, 1057 lehrt eine Rune");
    f.arts().learn_all();
    for (const int id : {1010, 1012, 1014, 1015, 1016})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));

    uint32_t gob = f.goblin(2);
    check(started(f.make(1014, 0)), "1014: Ehrfurcht auf sich selbst");
    check(f.arts().holds(gob) && f.arts().held_left(gob) > 2.0,
          "1014: der Goblin steht still, " + num(f.arts().held_left(gob)));
    const game::Creature* t = f.creature(gob);
    check(std::hypot(t->x - f.hero().x, t->y - f.hero().y) > 120, "1014: und ist zurückgestoßen");

    f.arts().reset();
    f.home();
    f.clear();
    const float attack = f.ch().block().attack, defense = f.ch().block().defense;
    check(started(f.make(1015, 0)) && f.arts().effect_left(1015) > 39, "1015: 39,5 + 0,5 L Sekunden");
    check(f.make(1015, 0) == game::ArtOrder::Locked, "1015: gesperrt, solange sie hält");
    check(f.ch().block().attack > attack * 1.5f && f.ch().block().defense > defense * 1.4f,
          "1015: A " + num(attack) + " auf " + num(f.ch().block().attack) + ", D " + num(defense) + " auf " +
              num(f.ch().block().defense));

    f.arts().reset();
    f.home();
    f.clear();
    gob = f.goblin(3);
    check(started(f.make(1016, 0)) && f.arts().effect_left(1016) > 39, "1016: Klingenblick");
    f.run(3.5);
    check(f.lost(gob) > 0, "1016: die Wirkung trifft nahe Gegner, Schaden " + std::to_string(f.lost(gob)));

    f.arts().reset();
    f.home();
    f.clear();
    check_backbreaker(f);

    f.arts().reset();
    f.home();
    f.clear();
    const uint32_t a = f.goblin(2), b = f.goblin(2, 1);
    check(started(f.make(1012, a)) && f.arts().strikes() >= 1, "1012: Hand Gottes trifft das Ziel");
    check(f.lost(a) > 0 || f.lost(b) > 0, "1012: Schaden");
}
