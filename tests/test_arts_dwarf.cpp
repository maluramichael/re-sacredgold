// Zwerg: Gier, Minen, Eingraben, Abschlag, Wucht, Kriegsrausch, die Kanonenkünste und Kriegsschrei (engine/game/
// arts_dwarf.cpp).
#include "art_fixture.h"

namespace {
// Whether a sound of the arts was emitted since the last take_events.
bool heard(ArtFixture& f, uint16_t sound) {
    bool found = false;
    for (const game::CombatEvent& e : f.combat().take_events())
        found = found || (e.kind == game::CombatEvent::Kind::Art && e.sound == sound);
    return found;
}
}  // namespace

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
    f.combat().take_events();
    check(started(f.make(1086, gob)), "1086: Mörser");
    f.run(2.0);
    check(f.lost(gob) > 0, "1086: die Granate trifft, Schaden " + std::to_string(f.lost(gob)));
    check(heard(f, 2114), "1086: the muzzle fires");

    again(f);
    gob = f.goblin(3);
    f.combat().take_events();
    check(started(f.make(1087, gob)), "1087: Kanone");
    check(f.lost(gob) > 0, "1087: der Schuss trifft, Schaden " + std::to_string(f.lost(gob)));
    check(heard(f, 2116), "1087: the muzzle fires");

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

// SAC-6046: the frenzy's attack speed, the greed's drops, the war cry's followers, the flyer's blows of 1083 and the
// guns of 1078 to 1080 (docs/combat/kampfkuenste.md, "Wood Elf and Dwarf: what the original does").
namespace {

void check_greed_frenzy(ArtFixture& f) {
    // 55: the value of each drop of his kills is the record's value 1 at the level (15 + 5 L).
    check(f.arts().greed() == 0, "55: no greed before the art");
    check(started(f.make(55, 0)) && f.arts().greed() == 20,
          "55: the greed's value 15 + 5 L, " + std::to_string(f.arts().greed()));

    // 58 and 59: the armour's fire resistance and the steel's effect (0x52869E, 0x52888F).
    again(f);
    const float fire = f.ch().block().resistance[rules::kFire];
    check(started(f.make(58, 0)) && f.arts().effect_left(58) > 30 && f.ch().block().resistance[rules::kFire] > fire,
          "58: the dwarven armour raises the fire resistance, " + num(fire) + " to " +
              num(f.ch().block().resistance[rules::kFire]));
    again(f);
    check(started(f.make(59, 0)) && f.arts().effect_left(59) > 20,
          "59: the dwarven steel holds " + num(f.arts().effect_left(59)));

    // 1082: each landed strike raises the frenzy and with it the attack speed (0x56DC09, 0x584FFC).
    again(f);
    const int speed0 = f.ch().block().attack_speed;
    check(started(f.make(1082, 0)), "1082: made");
    const uint32_t gob = f.goblin(1);
    check(f.combat().attack(gob), "1082: attack ordered");
    f.combat().set_held(true);
    int best = speed0;
    for (int i = 0; i < 8; ++i) {
        f.run(0.5);
        best = (std::max)(best, f.ch().block().attack_speed);
    }
    check(best > speed0 && best <= 220,
          "1082: the attack speed climbs, " + std::to_string(speed0) + " to " + std::to_string(best));
    f.combat().set_held(false);
}

void check_war_cry(ArtFixture& f) {
    // 1089: each follower, whatever its distance, takes A and D at half the values.
    again(f);
    const uint32_t friend_id = f.goblin(4);
    game::hire(*f.creature(friend_id), game::Follow::Fighter);
    const float attack = f.combat().ensure(friend_id)->block.attack;
    check(started(f.make(1089, 0)), "1089: made");
    const float boosted = f.combat().ensure(friend_id)->block.attack;
    check(boosted > attack * 1.1f, "1089: the follower's A rises, " + num(attack) + " to " + num(boosted));
    f.run(40.0);
    check(std::fabs(f.combat().ensure(friend_id)->block.attack - attack) < 0.5f,
          "1089: and falls back after 29.5 + 0.5 L s");
}

void check_flyer(ArtFixture& f) {
    game::HeroInventory& inv = f.ch().inventory();
    // 1083: the flyer's blows, one creature in its way is struck, thrown on and held 2 s.
    again(f);
    inv.unequip_to_backpack(13);
    inv.add_equipped(game::make_inventory_item(f.s->data(), 1738), 13);
    f.ch().set_difficulty(rules::Difficulty::Bronze);
    f.run(0.5);
    const int wc = f.combat().hero().weapon_class;
    if (wc == 2 || wc == 3) {
        const uint32_t near_id = f.goblin(1), far_id = f.goblin(6);
        f.recharge();
        const game::Creature* n = f.creature(near_id);
        check(started(f.arts().make(1083, near_id, n->x, n->y, 0)), "1083: made");
        for (double t = 0; t < 4.0 && f.arts().held_left(near_id) <= 0; t += kDt) f.run(kDt);
        check(f.arts().held_left(near_id) > 0, "1083: the target is thrown and held");
        game::Creature* blocker = f.creature(far_id);  // another creature stands in the flyer's way
        blocker->x = n->x + (n->x - f.hero().x) * 0.3;
        blocker->y = n->y + (n->y - f.hero().y) * 0.3;
        f.run(0.5);
        check(f.lost(far_id) > 0 && f.arts().held_left(far_id) > 0.1,
              "1083: the creature in the way is struck and held 2 s, " + std::to_string(f.lost(far_id)) + ", " +
                  num(f.arts().held_left(far_id)));
    }
}

void check_guns(ArtFixture& f) {
    game::HeroInventory& inv = f.ch().inventory();
    // 1078 to 1080 with a pistol (kind 13): five shots at the target and the three nearest others.
    again(f);
    inv.unequip_to_backpack(13);
    inv.add_equipped(game::make_inventory_item(f.s->data(), 1855), 13);
    f.ch().set_difficulty(rules::Difficulty::Bronze);
    f.run(0.5);
    check(f.combat().hero().gun_kind == 13,
          "pistol: the hero holds a gun, kind " + std::to_string(f.combat().hero().gun_kind));
    const uint32_t first = f.goblin(3), second = f.goblin(3, 1), third = f.goblin(4);
    // A shot may miss: five casts, each of the three creatures must have been hit by then.
    bool made = true;
    int shots = 0;
    for (int i = 0; i < 5; ++i) {
        made = made && started(f.make(1078, first));
        shots += f.arts().strikes();
    }
    check(made, "1078 with a pistol: made");
    check(shots >= 15 && f.lost(first) > 0 && f.lost(second) > 0 && f.lost(third) > 0,
          "1078 with a pistol: the shots strike the target and the two others, " + std::to_string(shots) + ": " +
              std::to_string(f.lost(first)) + ", " + std::to_string(f.lost(second)) + ", " +
              std::to_string(f.lost(third)));
    f.heal(first);
    check(started(f.make(1080, first)) && f.arts().strikes() >= 2,
          "1080 with a pistol: all shots at the target, " + std::to_string(f.arts().strikes()));
}

}  // namespace

SACRED_TEST_DATA(combat_arts_dwarf_more) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    check_greed_frenzy(f);
    check_war_cry(f);
    check_flyer(f);
    check_guns(f);
}
