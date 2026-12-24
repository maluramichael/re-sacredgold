// Dunkelelf: Natter, Panther, Seelenfänger, Schutz, Testosteron, Adrenalin und die Fallen (engine/game/
// arts_dark_elf.cpp).
#include "art_fixture.h"

namespace {

bool looping(ArtFixture& f, uint16_t sound) {
    for (const game::ArtLoop& l : f.arts().loops())
        if (l.sound == sound) return true;
    return false;
}

void boons(ArtFixture& f) {
    again(f);
    const float poison = f.ch().block().damage_factor[3];
    check(started(f.make(1047, 0)) && std::fabs(f.ch().block().damage_factor[3] - poison - 0.25f) < 0.001f,
          "1047: poison factor " + num(poison) + " to " + num(f.ch().block().damage_factor[3]));
    check(looping(f, 2053), "1047: its sound lasts");
    check(started(f.make(1048, 0)) && std::fabs(f.arts().health_regen_factor() - 1.25f) < 0.001f,
          "1048: regeneration times 1.25, " + num(f.arts().health_regen_factor()));
}

void soulcatcher(ArtFixture& f) {
    again(f);
    uint32_t gob = f.goblin(3);
    f.combat().script_health(gob, 0);
    f.run(4.0);
    check(f.creature(gob) != nullptr, "1044: without it the body lies 20 s");
    again(f);
    check(started(f.make(1044, 0)) && looping(f, 2068), "1044: Seelenfänger sounds");
    gob = f.goblin(3);
    const uint32_t kept = f.goblin(2);
    f.creature(kept)->dialog = true;  // a held body
    f.ch().set_health(10);
    f.combat().script_health(gob, 0);
    f.combat().script_health(kept, 0);
    f.run(4.0);
    check(f.creature(gob) == nullptr, "1044: the body goes 2 s after the death");
    check(f.creature(kept) != nullptr, "1044: a held body stays");
    check(f.ch().health() >= 50 && f.ch().health() < 90, "1044: one soul heals 40, " + std::to_string(f.ch().health()));
}

void trap_ball(ArtFixture& f) {
    again(f);
    const uint32_t gob = f.goblin(3);
    f.recharge();
    f.combat().take_events();
    check(started(f.arts().make(1049, gob, f.creature(gob)->x, f.creature(gob)->y, 0)), "1049: thrown");
    double high = 0;
    bool thrown = false, burst = false;
    for (int i = 0; i < 180; ++i) {
        f.run(kDt);
        for (const game::ArtVisual& v : f.arts().visuals())
            if (v.kind == game::ArtVisual::Kind::Bolt && v.art == 1049) high = (std::max)(high, v.lift);
        for (const game::CombatEvent& e : f.combat().take_events()) {
            thrown = thrown || e.sound == 2057;
            burst = burst || e.sound == 2056;
        }
    }
    check(high > 80, "1049: the ball flies in an arc, " + num(high));
    check(thrown && burst, "1049: sounds of the throw and the landing");
}

// The lasting sounds of the traps and skill 26 (trap lore).
void traps(ArtFixture& f) {
    const int ground[3][2] = {{1050, 2010}, {1051, 2067}, {1052, 2054}};
    for (const auto& [art, sound] : ground) {
        again(f);
        check(started(f.make(art, 0)), std::to_string(art) + ": laid");
        f.run(2.5);
        check(looping(f, uint16_t(sound)), std::to_string(art) + ": its sound lasts");
    }

    for (HeroArt& a : f.ch().mutable_arts())
        if (a.id == 1049) a.level = 10;
    auto bomb = [&] {
        again(f);
        f.run(0.3);
        const uint32_t target = f.goblin(3);
        check(started(f.make(1049, target)), "1049: bomb");
        f.run(2.0);
        return f.lost(target);
    };
    f.ch().add_experience(2000000);  // skills to learn come with levels
    f.ch().set_health(f.ch().max_health());
    const int plain = bomb();
    check(f.ch().learn_skill(26), "skill 26 (trap lore) learned");
    const int after = bomb();
    check(after > plain, "1049: skill 26 raises the trap, " + std::to_string(plain) + " to " + std::to_string(after));
}

}  // namespace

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
    boons(f);
    soulcatcher(f);
    trap_ball(f);
    traps(f);
}
