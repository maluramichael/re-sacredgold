// Dämonin: Höllendiskus, Ruf des Todes, Höllenfeuer, Tentakel, Chor, Gestalt, Kampfsturm und die Formen (engine/game/
// arts_daemon.cpp).
#include "art_fixture.h"

namespace {

// 1097: effect 3 raises the physical damage factor by (15 + 5 L) / 100 (0x51A6C9)
void check_form_factor(ArtFixture& f) {
    again(f);
    const float phys = f.ch().block().damage_factor[rules::kPhysical];
    check(started(f.make(1097, 0)), "1097: Form");
    const float after = f.ch().block().damage_factor[rules::kPhysical];
    check(std::fabs((after - phys) - 0.20f) < 0.005f,
          "1097: physical damage factor " + num(phys) + " to " + num(after) + " (+0.2 at level 1)");
}

// 1098: effect 53 turns 1 - 0.871^L of the physical damage into fire (0x57CA45), the poison factor rises 0.02 L
void check_fire_form(ArtFixture& f) {
    const rules::CombatBlock before = f.ch().block();
    check(started(f.make(1098, 0)) && f.arts().effect_left(1098) > 30, "1098: Feuerform");
    const rules::CombatBlock& now = f.ch().block();
    check(before.damage_max[rules::kPhysical] > 0 && now.damage_max[rules::kFire] > before.damage_max[rules::kFire] &&
              now.damage_max[rules::kPhysical] < before.damage_max[rules::kPhysical],
          "1098: physical max " + num(before.damage_max[rules::kPhysical]) + " to " +
              num(now.damage_max[rules::kPhysical]) + ", fire max " + num(before.damage_max[rules::kFire]) + " to " +
              num(now.damage_max[rules::kFire]));
    check(std::fabs(now.damage_factor[rules::kPoison] - before.damage_factor[rules::kPoison] - 0.02f) < 0.002f,
          "1098: the poison factor rises by 0.02 L (a slip of the original, 0x57B5C8)");
}

// the breath stops at the point and lays its fires across its way
void check_fire_lines(ArtFixture& f) {
    again(f);
    check(started(f.make(1098, 0)), "1098 again");
    const game::Hero& h = f.hero();
    f.recharge();
    check(started(f.arts().make(1102, 0, h.x + 200, h.y, 0)), "1102: to a point");
    for (double d = 0; d < 15 && f.arts().busy(); d += 1.0 / 60) f.run(1.0 / 60);
    f.run(2.5);
    int lines = 0;
    for (const game::ArtVisual& v : f.arts().visuals()) lines += v.art == 1102 && v.kind == game::ArtVisual::Kind::Ring;
    check(lines >= 2, "1102: fire lines at the end of the breath, " + std::to_string(lines));
    const game::ArtVisual* line = nullptr;
    for (const game::ArtVisual& v : f.arts().visuals())
        if (v.art == 1102 && v.kind == game::ArtVisual::Kind::Ring) line = &v;
    const uint32_t prey = f.goblin(3);
    if (line && prey) {
        game::Creature* pc = f.creature(prey);
        pc->x = pc->home_x = line->x;
        pc->y = pc->home_y = line->y;
        f.run(1.0);
        check(f.lost(prey) > 0, "1102: who meets a fire line burns, " + std::to_string(f.lost(prey)));
    }
}

// 63: two objects each give effects 4 (fire factor), 59 (4 + L fire) and 1 (A), 29 + L s (0x5283B4)
void check_force_of_hell(ArtFixture& f) {
    again(f);
    const rules::CombatBlock before = f.ch().block();
    check(started(f.make(63, 0)) && f.arts().effect_left(63) > 25, "63: Höllenkraft");
    const rules::CombatBlock& now = f.ch().block();
    check(now.attack > before.attack && now.damage_factor[rules::kFire] > before.damage_factor[rules::kFire],
          "63: A " + num(before.attack) + " to " + num(now.attack) + ", fire factor " +
              num(before.damage_factor[rules::kFire]) + " to " + num(now.damage_factor[rules::kFire]));
    f.run(32.0);
    check(f.ch().block().attack == before.attack, "63: the effects end after 29 + L seconds");
}

}  // namespace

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
    {
        const game::Creature* gc = f.creature(gob);
        check(gc && gc->time_factor < 0.95 && gc->time_factor >= 0.5,
              "66: the creature's time is slowed by the level ratio (effect 15), factor " +
                  num(gc ? gc->time_factor : 0));
    }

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

    check_form_factor(f);

    again(f);
    gob = f.goblin(3);
    check_fire_form(f);
    check(started(f.make(1102, gob)), "1102: Feuerhauch");
    f.run(5.0);
    check(f.lost(gob) > 0, "1102: der Strahl trifft, Schaden " + std::to_string(f.lost(gob)));
    check_fire_lines(f);

    check_force_of_hell(f);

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
