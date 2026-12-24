// Kampfmagier: Phasen, Wasserform, Feuerspirale, Bannkreis, Fegefeuer, Fleischstein, Meteoriten, Wirbelwind,
// Eissplitter, Frostring (engine/game/arts_mage.cpp).
#include "art_fixture.h"
#include "gamedata/items.h"
#include "rules/item_rules.h"

namespace {

void set_level(ArtFixture& f, int id, int level) {
    for (HeroArt& a : f.ch().mutable_arts())
        if (a.id == id) a.level = uint8_t(level);
}

// The first one-handed melee weapon of the game, as a creature's equipment.
int32_t some_blade(ArtFixture& f) {
    const GameData& g = f.s->data();
    for (size_t t = 1; t < g.items.size(); ++t) {
        const WeaponRecord* w = g.weapons.find(uint32_t(t));
        if (w && g.items[t].category() == rules::cat::Weapon && w->weapon_kind != 7 && w->weapon_kind != 12)
            return int32_t(t);
    }
    return 0;
}

void chain_and_frost(ArtFixture& f) {
    again(f);
    uint32_t gob = f.goblin(2);
    const uint32_t second = f.goblin(2, 1);
    check(started(f.make(33, gob)), "33: Blitzschlag");
    f.run(1.5);
    check(f.lost(second) > 0 && f.lost(gob) > f.lost(second),
          "33: leaps to the other and back, " + std::to_string(f.lost(gob)) + " and " + std::to_string(f.lost(second)));

    again(f);
    gob = f.goblin(2);
    check(started(f.make(35, 0)), "35: Frostring again");
    const uint32_t outside = f.goblin(8);  // placed now, it has no time to walk in
    f.run(0.1);
    check(std::fabs(f.creature(gob)->time_factor - 5.0f / 15.0f) < 0.01f,
          "35: a foe of level 5 at art level 1 runs at a third, " + num(f.creature(gob)->time_factor));
    check(f.creature(outside)->time_factor == 1.0f, "35: beyond 5 cells no slowing");
    f.run(27);
    check(f.creature(gob)->time_factor == 1.0f, "35: over after 25 s");
}

void gust(ArtFixture& f) {
    again(f);
    const uint32_t gob = f.goblin(2);
    const int32_t blade = some_blade(f);
    f.creature(gob)->equipment = {blade};
    f.combat().refresh_block(gob);
    f.combat().ensure(gob)->health = f.combat().ensure(gob)->block.max_health = 1000000;
    f.combat().ensure(gob)->level = 1;
    set_level(f, 28, 8);  // above the creature's level by more than 3: it disarms surely
    f.run(0.3);           // the new level's recharge time is counted in
    const float armed = f.combat().fight(gob)->block.attack, guard = f.ch().block().defense;
    const size_t lying = f.in->ground_items().size();
    check(started(f.make(28, 0)) && f.arts().effect_left(28) > 40, "28: Windböe 44 + L Sekunden");
    f.run(2.5);
    check(f.ch().block().defense == guard, "28: no stats, the twister only deflects");
    int turned = 0;
    for (int i = 0; i < 100; ++i) turned += f.arts().turns_arrow(5) ? 1 : 0;
    check(turned > 30, "28: deflects arrows, " + std::to_string(turned) + " of 100");
    check(f.lost(gob) > 0, "28: strikes about her, " + std::to_string(f.lost(gob)));
    check(f.creature(gob)->equipment.empty() && f.in->ground_items().size() == lying + 1,
          "28: the weapon lies on the ground");
    check(f.combat().fight(gob)->block.attack < 0.3f * armed,
          "28: A " + num(armed) + " to " + num(f.combat().fight(gob)->block.attack));
}

void skin_and_wall(ArtFixture& f) {
    again(f);
    uint32_t gob = f.goblin(2);
    const float fire = f.ch().block().resistance[1], defense = f.ch().block().defense;
    check(started(f.make(24, 0)), "24: Flammenhaut");
    f.run(2.5);
    check(f.ch().block().defense > defense * 1.1f && f.ch().block().resistance[1] >= fire + 60,
          "24: D and fire resistance, " + num(f.ch().block().resistance[1]));
    check(f.lost(gob) > 0, "24: the fire about her burns, " + std::to_string(f.lost(gob)));

    again(f);
    gob = f.goblin(3);
    const float magic = f.ch().block().resistance[2];
    check(started(f.make(30, 0)), "30: Schildwall");
    f.run(1.5);
    check(f.ch().block().resistance[2] >= magic + 60, "30: the resistances a second later");
    int turned = 0;
    for (int i = 0; i < 100; ++i) turned += f.arts().turns_spell(5, 50) ? 1 : 0;
    check(turned > 30 && f.lost(gob) == 0, "30: turns spells aside and shares none, " + std::to_string(turned));
}

// Cataract, mana spring and Reiki.
void boons(ArtFixture& f) {
    again(f);
    const int speed = f.ch().block().attack_speed;
    check(started(f.make(27, 0)), "27: Katarakt");
    f.run(2.0);
    check(f.ch().block().attack_speed > speed, "27: attack speed (effect 28) " + std::to_string(speed) + " to " +
                                                   std::to_string(f.ch().block().attack_speed));

    again(f);
    auto recharged = [&] {
        f.recharge();
        for (HeroArt& a : f.ch().mutable_arts())
            if (a.id == 5) a.remaining = 1000;
        f.run(0.1);  // held at the art's full time
        const float full = f.remaining(5);
        f.run(0.5);
        return full - f.remaining(5);
    };
    const float plain = recharged();
    check(started(f.make(31, 0)), "31: Geistige Aue");
    const float fed = recharged();
    check(fed > plain * 1.5f, "31: arts recharge faster, " + num(plain) + " to " + num(fed));

    again(f);
    check(started(f.make(32, 0)) && std::fabs(f.arts().health_regen_factor() - 2.5f) < 0.01f,
          "32: Reiki multiplies the regeneration by 1 + 1.5, " + num(f.arts().health_regen_factor()));
}

}  // namespace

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
    chain_and_frost(f);
    gust(f);
    skin_and_wall(f);
    boons(f);
}
