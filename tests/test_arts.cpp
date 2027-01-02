// Kampfkünste und Zauber im Spiel (engine/game/arts.h, docs/module-combat.md "Kampfkünste im Spiel").
#include "art_fixture.h"
#include "hud/hero_item_sink.h"
#include "hud/hud_text.h"

SACRED_TEST_DATA(combat_regeneration_skills) {
    for (const bool gear : {false, true}) {
        ArtFixture f(game_dir, 1);
        game::HeroCharacter::Restore r;
        r.sheet = f.ch().sheet();
        r.sheet.skills = {{10, gear ? 9 : 10}, {12, 1}};
        r.health = 1;
        r.arts.push_back({1, 18, 1, 0, 1, 0, 1, 2});
        auto blade = game::make_inventory_item(f.s->data(), 7901);
        if (gear) {
            blade.values.bonus_effect[0] = 609;
            blade.values.bonus_effect[1] = 611;
            blade.values.bonus_effect[2] = 818;
            blade.values.bonus_effect[3] = 813;
            blade.values.bonus_value[0] = blade.values.bonus_value[1] = 1;
            blade.values.bonus_value[2] = 10;
            blade.values.bonus_value[3] = 20;
        }
        check(r.inventory.add_equipped(blade, rules::kRightHand) != 0, "Equip the Seraphim blade");
        f.ch().restore(std::move(r));
        const auto sheet = hud::stats_view(f.ch());
        check(sheet.skills.size() == 2 && sheet.skills[0].level == 10 && sheet.skills[1].level == (gear ? 2 : 1) &&
                  sheet.attributes[rules::kPhysRegen] == (gear ? 32 : 22) && sheet.attributes[rules::kMagRegen] == 22 &&
                  sheet.max_health == (gear ? 209 : 169),
              "Native Seraphim sheet with maximum health " + num(sheet.max_health));
        f.run(0.1);
        const float speed = (2 - f.remaining(18)) * 10;
        const float bonus = gear ? 20 + 12 + 576.0f / 51 : 12;
        check(std::fabs(speed - (1 + bonus / 100) * 1.22f) < 0.001f, "Meditation spell speed " + num(speed));
        f.run(15.9);
        check(std::fabs(f.ch().block().health_regen_bonus - 49.9322f) < 0.001f && f.ch().health() == 33,
              "Constitution 10 takes 1 HP to 33 in 160 ticks, got " + num(f.ch().health()));
    }
}

// Ohne Spieldaten: die Tabellen aus der Exe, die Bilder je Kunst und die Abläufe.
SACRED_TEST(combat_arts_tables) {
    const rules::WeaponArtRecord* a = rules::known_weapon_art(1017);
    const rules::SpellRecord* s = rules::known_spell(13);
    check(a && a->regen_base == 9 && a->regen_step == 6 && a->distance == -330 && a->classes == 1,
          "1017: 9 + 6 L, Abstand -330, Seraphim");
    check(s && s->regen_base == 3 && s->regen_step == 2 && rules::spell_pair(*s, 0, 1) == 8 &&
              rules::spell_pair(*s, 2, 1) == 35,
          "Zauber 13: 3 + 2 L, 2 + 6 L physisch, 14 + 21 L magisch");
    const rules::SpellRecord* r = rules::known_spell(51);
    check(r && rules::spell_pair(*r, 0, 1) == 8 && rules::spell_pair(*r, 2, 1) == 10,
          "Geschoss 51: 5 + 3 L physisch, 6 + 4 L magisch");
    std::string missing;
    for (const int id : kSeraphimArts) {
        const bool spell = rules::known_spell(id) != nullptr;
        const hud::ArtImages img = hud::art_images(spell ? 1u : 2u, uint32_t(id));
        if (game::art_style(id) == game::ArtStyle::None || !hud::hud_piece(img.grey) || !hud::hud_piece(img.pale) ||
            !hud::hud_piece(img.vivid) || !game::art_name_text(id))
            missing += " " + std::to_string(id);
    }
    check(missing.empty(), "alle 17 Künste der Seraphim haben Ablauf, drei Bilder und Namen" + missing);
}

// 1054: the weapon bone carries the blade straight ahead and back (0x504D29), so it also hits who stands next to her.
SACRED_TEST_DATA(combat_arts_blades_close) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    const std::string body = f.s->types().get(1).model;
    double ahead = 0, aside = 0;
    const game::MotionTiming m = f.models->fight_timing(body, game::FightMotion::Slot, 1, 148);
    for (int i = 0; i <= 100; ++i) {
        const Vec3 at = f.models->bone_at(body, 148, "Bone_weapon_01", m.duration * i / 100.0).value_or(Vec3{});
        ahead = std::max(ahead, double(at.x));
        aside = std::max(aside, std::fabs(double(at.y)));
    }
    check(ahead > 220 && ahead < 240 && aside < 100, "way of the blade: " + num(ahead) + " ahead, " + num(aside));
    check(!f.models->bone_at(body, 148, "Bone_weapon_02", 0), "her body has no second weapon bone");

    int stood = 0, struck = 0, hurt = 0;
    for (int cells = 1; cells <= 5; cells += 2)
        for (int side = 0; side < 8; ++side) {
            again(f);
            const uint32_t gob = f.goblin(cells, side);
            if (!gob) continue;
            ++stood;
            int strikes = 0;
            for (int k = 0; k < 3; ++k) {
                f.home();
                if (started(f.make(1054, gob))) strikes += f.arts().strikes();
            }
            struck += strikes >= 1 ? 1 : 0;
            hurt += f.lost(gob) > 0 ? 1 : 0;
        }
    check(stood >= 12 && struck == stood && hurt >= stood * 3 / 4,
          "goblins 1 to 5 cells away: " + std::to_string(struck) + " of " + std::to_string(stood) + " struck, " +
              std::to_string(hurt) + " lost health");
}

namespace {

bool holds(ArtFixture& f, uint32_t type) {
    const game::HeroInventory& inv = f.ch().inventory();
    for (const int slot : {int(rules::kLeftHand), int(rules::kRightHand)})
        if (const game::InventoryItem* it = inv.item(inv.equipped(slot)); it && it->type == type) return true;
    return false;
}

struct Throws {
    int stood = 0, struck = 0, hurt = 0, lying = 0, fetched = 0;
};

// One throw at a goblin: does it strike, stop at the goblin and go back into the hand?
void throw_once(ArtFixture& f, uint32_t gob, uint32_t weapon, Throws& n) {
    ++n.stood;
    const size_t before = f.in->ground_items().size();
    const double from_x = f.hero().x, from_y = f.hero().y;
    const double d = std::hypot(f.creature(gob)->x - from_x, f.creature(gob)->y - from_y);
    if (!started(f.make(1013, gob))) return;
    f.run(1.5);
    n.struck += f.arts().strikes() == 1 ? 1 : 0;
    n.hurt += f.lost(gob) > 0 ? 1 : 0;
    if (f.in->ground_items().size() != before + 1) return;
    const interact::GroundItem g = f.in->ground_items().back();
    // Stopped at the goblin: untouched it would fly on to twice the distance and 200.
    const double flown = std::hypot(g.x - from_x, g.y - from_y);
    n.lying += g.item.type == weapon && !holds(f, weapon) && flown > 1 && flown < d + 100 ? 1 : 0;
    n.fetched += f.in->use_now(g.object) && holds(f, weapon) ? 1 : 0;
}

uint32_t weapon_in_hand(ArtFixture& f) {
    for (const auto& [id, it] : f.ch().inventory().items())
        if (it.category == rules::cat::Weapon && f.ch().inventory().place_of(id) == game::ItemPlace::Equipped)
            return it.type;
    return 0;
}

}  // namespace

// 1013 (0x4FF0B0): the weapon leaves the hand, flies past the target, strikes the first foe on its way, lies on the
// ground there and goes back into the hand when picked up.
SACRED_TEST_DATA(combat_arts_thrown_weapon) {
    ArtFixture f(game_dir, 2);
    f.arts().learn_all();
    hud::HeroItemSink sink(*f.s);
    f.in->set_sink(&sink);
    const game::InventorySnapshot armed = f.ch().inventory().snapshot();
    const uint32_t weapon = weapon_in_hand(f);
    check(weapon != 0, "a new Gladiator holds a weapon");

    Throws n;
    for (int k = 0; k < 40; ++k) {  // 1 to 5 cells away, eight directions
        again(f);
        check(f.ch().inventory().restore(armed), "armed again");
        const uint32_t gob = f.goblin(1 + k / 8, k % 8);
        if (gob) throw_once(f, gob, weapon, n);
    }
    const std::string of = " of " + std::to_string(n.stood);
    check(
        n.stood >= 30 && n.struck == n.stood && n.hurt >= n.stood / 2,
        "goblins 1 to 5 cells away: " + std::to_string(n.struck) + of + " struck, " + std::to_string(n.hurt) + " hurt");
    check(n.lying == n.stood && n.fetched == n.stood, "the weapon lies at the goblin " + std::to_string(n.lying) + of +
                                                          ", back in the hand " + std::to_string(n.fetched));

    // The art needs a creature, and a weapon in a hand.
    again(f);
    check(f.ch().inventory().restore(armed), "armed again");
    const uint32_t gob = f.goblin(3, 0);
    check(f.make(1013, 0) == game::ArtOrder::NoTarget, "not at the ground");
    check(started(f.make(1013, gob)), "thrown");
    check(f.make(1013, gob) == game::ArtOrder::Refused, "no weapon, no throw");
}

// Attacke der Seraphim: sieben Schläge aus den Trefferzeitpunkten ihrer Bewegung, Regeneration wie im Original.
SACRED_TEST_DATA(combat_arts_flurry) {
    ArtFixture f(game_dir, 1);
    const game::MotionTiming m = f.models->fight_timing(f.s->types().get(1).model, game::FightMotion::Slot, 1, 211);
    check(m.valid && m.n_points == 7 && std::fabs(m.points[0] - 0.137f) < 0.002 &&
              std::fabs(m.points[6] - 0.747f) < 0.002,
          "Bewegung 211: sieben Trefferzeitpunkte 0,137 bis 0,747, gefunden " + std::to_string(m.n_points));
    const uint32_t gob = f.goblin(2);
    check(gob != 0, "Goblin gesetzt");
    check(f.ch().arts().size() >= 1 && f.arts().ready(1071), "Vorlage kennt 1071, bereit");
    const game::Creature* t = f.creature(gob);
    const game::ArtOrder o = f.arts().order(gob, t->x, t->y, 0);  // rechte Taste, gewählter Platz
    check(started(o) && f.arts().current() == 1071,
          std::string("rechte Taste führt 1071 aus: ") + game::art_order_name(o));
    bool posed = false;
    for (double d = 0; d < 12 && f.arts().busy(); d += kDt) {
        f.run(kDt);
        posed = posed || f.combat().hero_pose().action == game::FightPose::Action::Art;
    }
    check(posed, "der Held spielt die Bewegung der Kunst");
    check(f.arts().strikes() == 7 && f.lost(gob) > 0, "sieben Schläge, Schaden " + std::to_string(f.lost(gob)));
    check(f.remaining(1071) > 0 && f.ch().arts().size() == 1,
          "die Waffenkunst regeneriert; die Vorlage gibt keinen Zauber 18");
    check(f.arts().order(gob, t->x, t->y, 0) == game::ArtOrder::Recharging, "nicht bereit: kein zweites Mal");
    f.combat().cancel();
    const int a3 = f.ch().block().attributes[rules::kPhysRegen];
    const double need = f.remaining(1071) / rules::art_regen_speed(a3);
    f.run(need - 0.5);
    check(!f.arts().ready(1071), "kurz vorher noch nicht bereit");
    f.run(1.0);
    check(f.arts().ready(1071), "bereit nach Zeit / (1 + a3 / 100), " + num(need) + " s");
}

// With a bow the Seraphim's 1069 to 1071 are shots from where she stands (0x5038F0, 0x4DCB80).
SACRED_TEST_DATA(combat_arts_seraphim_bow) {
    ArtFixture f(game_dir, 1);
    const GameData& g = f.s->data();
    game::HeroInventory& inv = f.ch().inventory();
    for (const int slot : {rules::kLeftHand, rules::kRightHand})
        if (const uint32_t id = inv.equipped(slot)) {
            inv.pick_up(id);
            inv.stow_held();
        }
    for (uint32_t type = 1; type < g.items.size() && !f.combat().hero_ranged(); ++type) {
        const WeaponRecord* w = g.weapons.find(type);
        if (!w || w->weapon_kind != 7 || g.items[type].category() != rules::cat::Weapon) continue;
        const game::InventoryItem it = game::make_inventory_item(g, type);
        const int slot = rules::first_free_slot(1, inv.worn(), it.category, type, it.weapon_kind);
        if (slot < 0 || !inv.add_equipped(it, slot)) continue;
        f.ch().refresh();
        f.run(kDt);
    }
    check(f.combat().hero_ranged(), "the Seraphim holds a bow");
    f.arts().learn_all();
    for (const int id : {1069, 1070, 1071}) {
        again(f);
        const uint32_t gob = f.goblin(8), side = f.goblin(8, 1);
        const double x = f.hero().x, y = f.hero().y;
        check(started(f.make(id, gob)), std::to_string(id) + " with the bow starts");
        f.run(2.0);
        check(f.hero().x == x && f.hero().y == y, std::to_string(id) + ": she shoots from where she stands");
        check(f.lost(gob) > 0, std::to_string(id) + ": the arrow hits, damage " + std::to_string(f.lost(gob)));
        if (id == 1069) check(f.lost(side) > 0, "1069: the second arrow goes for the second foe");
    }
}

// The jump 1017 (0x44DFE0): an arc of a twelfth of the distance, ended before what arrows do not pass.
SACRED_TEST_DATA(combat_arts_jump) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    uint32_t gob = f.goblin(6);
    const auto fly = [&]() {
        double top = 0;
        for (int i = 0; i < 900 && f.arts().busy(); ++i) {
            f.run(kDt);
            top = (std::max)(top, f.hero().lift);
        }
        return top;
    };
    f.recharge();
    double x = f.hero().x, y = f.hero().y;
    const game::Creature* t = f.creature(gob);
    const double d = std::hypot(t->x - x, t->y - y);
    check(started(f.arts().make(1017, gob, t->x, t->y, 0)), "1017 starts");
    const double top = fly();
    check(top > 0 && top <= d / 12.0, "arc " + num(top) + " for the distance " + num(d));
    t = f.creature(gob);
    check(f.hero().lift == 0 && std::hypot(t->x - f.hero().x, t->y - f.hero().y) < 120 && f.lost(gob) > 0,
          "she lands at the goblin and strikes it");

    // The goblin is behind something closed when she takes off: she lands before it.
    again(f);
    gob = f.goblin(4);
    x = f.hero().x;
    y = f.hero().y;
    int wx = 0, wy = 0;
    for (int r = 2; r < 40 && !wx; ++r)
        for (int k = 0; k < 8 && !wx; ++k) {
            static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
            if (!f.s->terrain().spell_passes(f.hero().cell_x() + dx[k] * r, f.hero().cell_y() + dy[k] * r, 0)) {
                wx = dx[k] * r;
                wy = dy[k] * r;
            }
        }
    check(wx || wy, "a closed cell near the place");
    f.recharge();
    t = f.creature(gob);
    check(started(f.arts().make(1017, gob, t->x, t->y, 0)), "1017 starts again");
    game::Creature* g = f.creature(gob);
    g->x = g->home_x = game::cell_center_units(f.hero().cell_x() + wx * 2);
    g->y = g->home_y = game::cell_center_units(f.hero().cell_y() + wy * 2);
    fly();
    const double wall = std::hypot(wx, wy) * (game::cell_center_units(1) - game::cell_center_units(0));
    const double moved = std::hypot(f.hero().x - x, f.hero().y - y);
    check(moved < wall && f.s->terrain().spell_passes(f.hero().cell_x(), f.hero().cell_y(), 0),
          "she lands on open ground before it: " + num(moved) + " of " + num(wall));
}

// Alle Künste und Zauber der Seraphim an Goblins.
SACRED_TEST_DATA(combat_arts_seraphim) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    check(std::fabs(f.ch().block().spell_factor[rules::kMagic] - 1.4187f) < 0.002,
          "Faktor der Zauber 1,4187, gefunden " + num(f.ch().block().spell_factor[rules::kMagic]));
    std::string unknown;
    for (const int id : kSeraphimArts)
        if (!game::find_art(f.ch(), uint16_t(id))) unknown += " " + std::to_string(id);
    check(unknown.empty() && game::art_slot_count(f.ch()) == 5, "alle gelernt, fünf Plätze" + unknown);

    const uint32_t gob = f.goblin(2);
    const uint32_t gob2 = f.goblin(2, 1);
    check(gob && gob2, "zwei Goblins");

    game::ArtOrder o = f.make(1070, gob);
    check(started(o) && f.arts().strikes() == 1, "1070: ein Schlag");
    o = f.make(1072, gob);
    check(started(o) && f.arts().strikes() == 1, "1072: ein Tritt");
    f.run(4);  // Rückstoß vorbei
    o = f.make(1069, gob);
    int n = f.arts().strikes();
    check(started(o) && n >= 1, "1069: Rundum trifft zwei Goblins, Schläge " + std::to_string(n));
    o = f.make(1020, gob);
    n = f.arts().strikes();
    check(started(o) && n >= 1, "1020: Wirbelschlag trifft, Schläge " + std::to_string(n));
    f.run(5);
    f.home();
    o = f.make(1054, gob);
    n = f.arts().strikes();
    check(started(o) && n >= 1, "1054: Schleuderklingen treffen, Schläge " + std::to_string(n));

    f.home();
    f.clear();
    const uint32_t lone = f.goblin(2);
    o = f.make(1069, lone);
    n = f.arts().strikes();
    check(started(o) && n == 1, "1069: eine einzelne Kreatur trifft der Rundum einmal, Schläge " + std::to_string(n));

    f.home();
    f.clear();
    const uint32_t distant = f.goblin(4);
    const game::Creature* t = f.creature(distant);
    const double before = std::hypot(t->x - f.hero().x, t->y - f.hero().y);
    o = f.make(1017, distant);
    check(started(o) && f.arts().strikes() == 1, "1017: Sprung mit einem Schlag");
    t = f.creature(distant);
    const double after = std::hypot(t->x - f.hero().x, t->y - f.hero().y);
    check(after < before - 80, "1017: der Held landet beim Ziel (" + num(before) + " -> " + num(after) + ")");

    f.home();
    f.clear();
    const uint32_t g3 = f.goblin(3);
    f.combat().take_events();
    const game::ArtOrder bolt = f.make(13, g3);
    check(started(bolt) && f.lost(g3) > 0, "13: Blitz trifft sicher, Schaden " + std::to_string(f.lost(g3)));
    bool cast = false, act = false;
    for (const game::CombatEvent& e : f.combat().take_events()) {
        cast = cast || e.sound == 2034;
        act = act || e.sound == 2041;
    }
    check(cast && act, "13: Töne 2034 beim Wirken und 2041 bei der Tat");
    check(f.make(13, 0) == game::ArtOrder::NoTarget, "13 braucht ein Ziel");

    f.heal(g3);
    check(started(f.make(15, g3)), "15: Heiliges Licht");
    const int light = f.lost(g3);
    f.run(3);
    check(f.lost(g3) > light, "15: die Fläche trifft jede Sekunde");

    f.home();
    f.clear();
    check(started(f.make(17, 0)) && f.arts().effect_left(17) > 40, "17: Lichtklingen 44 + L Sekunden");
    check(f.make(17, 0) == game::ArtOrder::Locked, "17: gesperrt, solange sie halten");
    const uint32_t nearby = f.goblin(1);
    f.run(2.5);
    check(f.lost(nearby) > 0, "17: Klingen treffen nahe Gegner");

    f.arts().reset();
    f.home();
    f.clear();
    check(started(f.make(20, 0)) && f.arts().effect_left(20) > 40, "20: Licht");
    int dots = 0;
    for (const game::ArtVisual& v : f.arts().visuals())
        dots += v.kind == game::ArtVisual::Kind::Bolt && v.color == 0xffafafffu;
    check(dots == 21, "20: the ball of 21 glow points");
    check(f.arts().art_light() > 400 && f.arts().art_light() <= 700, "20: Licht bei Nacht, Radius 400 + 25 L");
    const uint32_t living = f.goblin(2);
    f.run(2.5);
    check(f.lost(living) == 0, "20: trifft nur Untote, Dämonen und Geister, keinen Goblin");

    f.arts().reset();
    f.home();
    f.clear();
    const uint32_t g18 = f.goblin(6);
    const double gx = f.creature(g18)->x, gy = f.creature(g18)->y;
    check(started(f.make(18, g18, 6)), "18: Verwirrung");
    const auto apart = [&] { return std::hypot(f.creature(g18)->x - f.hero().x, f.creature(g18)->y - f.hero().y); };
    check(f.arts().confused(g18) && f.arts().held_left(g18) <= 3.0 && f.arts().held_left(g18) > 1.0,
          "18: 3 s auf einen Goblin der Stufe 5 (im Original gesehen), noch " + num(f.arts().held_left(g18)));
    const uint64_t strikes = f.combat().stats().creature_strikes;
    f.creature(g18)->x = gx;  // back where it stood, out of reach
    f.creature(g18)->y = gy;
    const double far18 = apart();
    f.run(1.0);
    check(f.combat().stats().creature_strikes == strikes, "18: der Verwirrte schlägt nicht");
    check(apart() < far18, "18: er kommt aber heran (0x4E0509), " + num(far18) + " -> " + num(apart()));
    f.run(3);
    check(!f.arts().confused(g18), "18: danach vorbei");

    f.home();
    f.clear();
    const uint32_t a = f.goblin(2), b = f.goblin(2, 1);
    check(started(f.make(19, a, 6)) && f.arts().converted(a), "19: Bekehrung");
    check(!f.combat().attackable(a), "19: der Bekehrte ist kein Feind");
    f.run(6);
    check(f.lost(b) > 0, "19: er greift den anderen Goblin an");
    f.home();
    f.clear();
    const uint32_t c = f.goblin(2), d = f.goblin(2, 1);
    f.arts().apply_remote_effect(c, int(game::Combat::ArtEffect::Kind::Convert), 20, 0, 0);
    f.arts().apply_remote_effect(d, int(game::Combat::ArtEffect::Kind::Convert), 20, 0, 0);
    f.run(6);
    check(f.lost(c) > 0 && f.lost(d) > 0, "19: zwei Bekehrte bekämpfen sich (0x4EFE3F)");

    f.home();
    f.clear();
    const float attack = f.ch().block().attack;
    check(started(f.make(21, 0)), "21: Glaubensstärke");
    f.run(2);
    check(f.ch().block().attack > attack * 1.5f && f.arts().effect_left(21) > 40,
          "21: A von " + num(attack) + " auf " + num(f.ch().block().attack));
    check(started(f.make(22, 0)) && f.arts().effect_left(22) > 40, "22: Lichtschild");
    int turned = 0;
    for (int i = 0; i < 200; ++i) turned += f.arts().turns_arrow(5) ? 1 : 0;
    check(turned > 100 && turned < 160, "22: lenkt etwa 2(5L+9)/(L'+9+c) ab, " + std::to_string(turned) + " von 200");

    game::HeroInventory& inv = f.ch().inventory();
    const uint32_t weapon = inv.equipped(rules::kRightHand);
    check(weapon != 0, "die Vorlage hat eine Waffe in der Hand");
    o = f.make(1019, 0);
    check(started(o) && f.arts().effect_left(1019) > 28, "1019: 29,5 + 0,5 L Sekunden");
    check(!inv.equipped(rules::kRightHand) && !inv.equipped(rules::kLeftHand), "1019: beide Hände sind leer");
    bool saved = false;
    for (const game::InventorySnapshot::Worn& w : inv.snapshot().worn) saved = saved || w.item.id == weapon;
    check(saved, "1019: der Spielstand behält die Waffe in der Hand");
    const uint32_t shot = f.goblin(5);
    check(f.arts().shoots(260), "1019: jeder Angriff ist ein Schuss");
    f.combat().attack(shot);
    f.run(4);
    check(f.lost(shot) > 0 && std::hypot(f.creature(shot)->x - f.hero().x, f.creature(shot)->y - f.hero().y) > 0,
          "1019: Geschosse treffen, Schaden " + std::to_string(f.lost(shot)));
    f.run(31);
    check(f.arts().effect_left(1019) == 0 && !f.arts().shoots(260), "1019: endet");
    check(inv.equipped(rules::kRightHand) == weapon, "1019: die Waffe ist danach wieder da");

    f.home();
    f.clear();
    check(started(f.make(1018, 0)) && f.arts().effect_left(1018) > 24,
          "1018: BFG, 30 s ab der Tat in der Mitte der Bewegung");
    check(f.arts().shoots(260) && !f.arts().shoots(150), "1018: schießt ab 200");
    const game::InventoryItem* staff = inv.item(inv.equipped(rules::kRightHand));
    check(staff && staff->type == 3809 && !inv.equipped(rules::kLeftHand), "1018: der Stab 3809 in der Hand");
    check(inv.unequip_to_backpack(rules::kRightHand) != game::InventoryResult::Ok, "1018: der Stab bleibt dort");
    const uint32_t bfg = f.goblin(5);
    f.combat().attack(bfg);
    f.run(4);
    check(f.lost(bfg) > 0, "1018: Geschoss trifft, Schaden " + std::to_string(f.lost(bfg)));
    f.arts().reset();
    check(inv.equipped(rules::kRightHand) == weapon && !inv.hands_aside(), "1018: die Waffe ist zurück");
}

// Die Künste der anderen Klassen laufen an, enden und wirken.
SACRED_TEST_DATA(combat_arts_classes) {
    for (const int cls : {2, 3, 4, 5, 6, 8, 9}) {
        ArtFixture f(game_dir, cls);
        f.arts().learn_all();
        const std::vector<HeroArt> known = f.ch().arts();
        int made = 0, hits = 0;
        std::string failed;
        for (const HeroArt& a : known) {
            if (game::art_style(a.id) == game::ArtStyle::None) continue;
            if (cls == 8 && (a.id == 1083 || a.id == 1084)) continue;  // brauchen eine Zweihandwaffe
            if (cls == 9 && (a.id == 1091 || a.id >= 1101)) continue;  // brauchen die Gestalt oder eine Form
            if (cls == 6 && (a.id == 1025 || a.id == 1027 || (a.id >= 1029 && a.id <= 1041))) continue;  // Nachtkünste
            f.home();
            f.clear();
            const uint32_t gob = f.goblin(2);
            const rules::SpellRecord* s = rules::known_spell(a.id);
            const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
            const int launch = s ? s->launch : w->launch;
            const game::ArtOrder o = f.make(a.id, launch == rules::kLaunchEnemy || !launch ? gob : 0);
            f.run(1.5);
            if (!started(o) || f.arts().busy() || f.remaining(a.id) < 0)
                failed += " " + std::to_string(a.id) + " " + game::art_order_name(o);
            ++made;
            hits += f.lost(gob) > 0 ? 1 : 0;
        }
        check(made >= 2 && failed.empty() && hits >= 1, "Klasse " + std::to_string(cls) + ": " + std::to_string(made) +
                                                            " Künste, " + std::to_string(hits) + " mit Schaden" +
                                                            failed);
    }
}

// Plätze der Leiste: Klick wählt, rechte Taste legt die nächste Kunst darauf.
SACRED_TEST_DATA(combat_arts_bar) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    game::HeroCharacter& hero = f.ch();
    game::fill_art_bar(hero);
    check(hero.art_bar().ids[0] == 1071 && hero.art_bar().selected == 0, "erster Platz: 1071, gewählt");
    FontCache fonts;
    Ui ui(fonts);
    const UiScale us = make_ui_scale(1024, 768);
    ui.begin(nullptr, us, UiInput());
    hud::Hud h;
    hud::HudInput in;
    check(hud::Hud::target("art", us, 1, hero.level(), in.mouse_x, in.mouse_y), "Ziel art");
    in.mouse_x += 66 * us.scale;  // zweiter Platz
    in.left_pressed = true;
    hud::HudFrame out = h.frame(ui, in, hero, 720);
    check(out.over_ui && hero.art_bar().selected == 1, "Klick wählt den zweiten Platz");
    const uint16_t was = hero.art_bar().ids[1];
    in.left_pressed = false;
    in.right_pressed = true;
    h.frame(ui, in, hero, 720);
    check(hero.art_bar().ids[1] != was && hero.art_bar().ids[1] != 0, "rechte Taste legt eine andere Kunst darauf");
    std::vector<uint16_t> ids(std::begin(hero.art_bar().ids), std::end(hero.art_bar().ids));
    std::sort(ids.begin(), ids.end());
    check(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "keine Kunst doppelt");
}
