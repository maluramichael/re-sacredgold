// Dämonin: Höllendiskus, Ruf des Todes, Höllenfeuer, Tentakel, Chor, Gestalt, Kampfsturm und die Formen (engine/game/
// arts_daemon.cpp).
#include "art_fixture.h"

SACRED_TEST_DATA(combat_arts_daemon) {
    ArtFixture f(game_dir, 9);
    check(f.ch().arts().size() == 2,
          "neues Spiel: 1097 und 1092, Zauber 66 lehrt eine Rune, gefunden " + std::to_string(f.ch().arts().size()));
    f.arts().learn_all();
    for (const int id : {60, 62, 64, 65, 66, 67, 1091, 1094, 1097, 1098, 1099, 1100, 1101, 1102, 1103})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));

    uint32_t gob = f.goblin(3);
    check(started(f.make(60, 0)), "60: Höllendiskus");
    f.run(6.0);
    check(f.lost(gob) > 0, "60: die Scheibe trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    check(started(f.make(62, 0)) && f.arts().effect_left(62) > 20, "62: Ruf des Todes");
    check(f.arts().death_call_factor() >= 1.0f, "62: Faktor " + num(f.arts().death_call_factor()));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(64, gob)), "64: Höllenfeuer");
    f.run(6.0);
    check(f.lost(gob) > 0, "64: trifft zufällig einen Gegner, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    check(started(f.make(65, 0)) && f.arts().effect_left(65) > 40, "65: Tentakel 44 + L Sekunden");

    again(f);
    gob = f.goblin(2);
    check(started(f.make(66, 0)), "66: Chor");
    f.run(3.0);
    check(f.lost(gob) > 0, "66: der Goblin leidet, Schaden " + std::to_string(f.lost(gob)));

    // Höllenfurcht 67 (OpenSacred "The Daemon's spells"): fünf Stellen um ihn, wer im Umkreis 150 steht, hat für 1 s
    // A und D auf 100 / (110 + 10 L) (bei L 1: 1 / 1,2), nach den 25 s wieder die alten Werte.
    again(f);
    gob = f.goblin(2);
    const game::CreatureFight* gf = f.combat().fight(gob);
    const float ga = gf ? gf->block.attack : 0, gd = gf ? gf->block.defense : 0;
    check(started(f.make(67, 0)), "67: Höllenfurcht");
    f.run(0.5);
    gf = f.combat().fight(gob);
    check(gf && ga > 0 && std::fabs(gf->block.attack - ga / 1.2f) < ga * 0.002f &&
              std::fabs(gf->block.defense - gd / 1.2f) < gd * 0.002f,
          "67: A " + num(ga) + " auf " + num(gf ? gf->block.attack : 0) + ", D " + num(gd) + " auf " +
              num(gf ? gf->block.defense : 0) + " (durch 1,2)");
    f.run(26.5);
    gf = f.combat().fight(gob);
    check(gf && gf->block.attack == ga && gf->block.defense == gd, "67: nach den 25 s gelten die alten Werte wieder");

    again(f);
    gob = f.goblin(3);
    check(f.make(1091, gob) == game::ArtOrder::Refused, "1091: nur in der Gestalt 1094");
    const float defense = f.ch().block().defense;
    check(started(f.make(1094, 0)) && f.arts().effect_left(1094) > 20, "1094: Gestalt");
    check(f.ch().block().defense > defense, "1094: D steigt, " + num(defense) + " auf " + num(f.ch().block().defense));
    check(started(f.make(1091, gob)) && f.arts().strikes() >= 1, "1091: Kampfsturm schlägt zu");
    check(f.arts().effect_left(1094) == 0, "1091: die Gestalt endet mit dem Schlag");

    again(f);
    const float attack = f.ch().block().attack;
    check(started(f.make(1097, 0)) && f.arts().effect_left(1097) > 30 && f.ch().block().attack > attack,
          "1097: Form, A " + num(attack) + " auf " + num(f.ch().block().attack));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1098, 0)) && f.arts().effect_left(1098) > 30, "1098: Feuerform");
    check(started(f.make(1102, gob)), "1102: Feuerhauch");
    f.run(5.0);
    check(f.lost(gob) > 0, "1102: der Strahl trifft, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(2);
    check(f.make(1101, gob) == game::ArtOrder::Refused, "1101: nur in der Giftform");
    check(started(f.make(1099, 0)) && started(f.make(1101, 0)), "1099 und 1101: Giftform, Giftring");
    f.run(4.0);
    check(f.lost(gob) > 0, "1101: Gift, Schaden " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    check(started(f.make(1100, 0)) && started(f.make(1103, gob)), "1100 und 1103: Energieform, Kaiser");
    f.run(3.0);
    check(f.lost(gob) > 0, "1103: Blitze treffen, Schaden " + std::to_string(f.lost(gob)));
}
