// Nachtform der Vampirin (engine/game/arts_night_form.cpp, docs/combat/nachtform.md): Werte und Tempo, Wartezeiten,
// Brand in der Sonne, Blutrausch und das Ende der Erweckten.
#include "art_fixture.h"
#include "game/clock.h"
#include "model/outfit.h"
#include "rules/item_sets.h"
#include "scene/actor_scene.h"
#include "scene/scene_outfit.h"

namespace {

long ticks(double seconds) {
    return std::lround(seconds / kDt);
}

constexpr double kHour = 60 * 60 / game::kGameSecondsPerSecond;  // eine Spielstunde in Sekunden

// Sekunden, bis die Sonne ihr das nächste Leben nimmt (limit: gar nicht); burn: wie viel, von health.
double next_burn(ArtFixture& f, double limit, int& burn, int& health) {
    const int64_t before = int64_t(f.combat().stats().damage_taken);
    for (long i = 0, n = ticks(limit); i < n; ++i) {
        health = f.ch().health();
        f.run(kDt);
        burn = int(int64_t(f.combat().stats().damage_taken) - before);
        if (burn > 0) return double(i + 1) * kDt;
    }
    return limit;
}

int skill_level(ArtFixture& f, int id) {
    for (const rules::SkillSlot& s : f.ch().block().skills)
        if (s.id == id) return s.level;
    return 0;
}

// Grundwerte des Typs 7 (0x557977) und 15 weniger Tempo (0x57CA2E); 1023 gibt alles zurück.
void check_values(ArtFixture& f) {
    const rules::CombatBlock day = f.ch().block();
    const CreatureRecord* six = f.s->data().creatures.find(6);
    const CreatureRecord* seven = f.s->data().creatures.find(7);
    check(six && seven, "Creature.pak hat beide Gestalten, 6 und 7");
    if (!six || !seven) return;
    check(started(f.make(1022, 0)), "1022: in die Nachtform");
    const rules::CombatBlock night = f.ch().block();
    bool same = true, differ = false;
    for (size_t i = 0; i < rules::kAttributes; ++i) {
        same = same && night.attributes[i] - day.attributes[i] == int(seven->base[i]) - int(six->base[i]);
        differ = differ || seven->base[i] != six->base[i];
    }
    check(same && differ, "Auf Stufe 1 unterscheiden sich die Attribute um die Grundwerte der Sätze 7 und 6");
    check(night.attack_speed == day.attack_speed - 15 && night.pace == day.pace - 15,
          "Angriffstempo " + std::to_string(day.attack_speed) + " und Gang fallen um 15");
    check(f.ch().sheet().stats.base[0] == int(six->base[0]), "Der Bogen (Spielstand) behält die Werte des Tages");
    check(started(f.make(1023, 0)) && f.ch().block().attributes == day.attributes &&
              f.ch().block().attack_speed == day.attack_speed && f.ch().block().max_health == day.max_health,
          "1023: alle Werte des Tages sind wieder da");
}

// Der Wechsel setzt die Tagkünste auf die volle Wartezeit (0x557336..0x55792B).
void check_waits(ArtFixture& f) {
    again(f);
    f.recharge();
    check(started(f.arts().make(1022, 0, f.hero().x, f.hero().y, 0)), "1022 für die Wartezeiten");
    while (f.arts().busy() && !f.arts().night_form()) f.run(kDt);
    const HeroArt* kick = game::find_art(f.ch(), 1076);
    check(kick && kick->regeneration > 0 && f.remaining(1076) > kick->regeneration - 0.5f,
          "1076 wartet nach dem Wechsel die volle Zeit, " + num(f.remaining(1076)));
}

// 0x560A16..0x560BBE: alle 4 s ⌊⌊H / 5⌋ f²⌋ mit f = L / (L + S), mindestens 1, nie das letzte Leben.
void check_sun(ArtFixture& f) {
    again(f);
    f.make(1022, 0);
    f.ch().set_health(f.ch().max_health());
    int burn = 0, health = 0;
    next_burn(f, 5, burn, health);
    const double factor = 1.0 / (1.0 + skill_level(f, 20));
    for (int i = 0; i < 3; ++i) {
        const double wait = next_burn(f, 5, burn, health);
        const int fifth = health / 5;
        const int expect = (std::max)(1, int(fifth * factor * factor));
        check(wait > 3.9 && wait < 4.1 && burn == expect,
              "Sonne: nach " + num(wait) + " s " + std::to_string(burn) + " von " + std::to_string(health) + " Leben");
    }
    for (long i = 0, n = ticks(4.5); i < n; ++i) {
        f.ch().set_health(1);
        f.run(kDt);
    }
    check(f.ch().health() == 1 && !f.combat().hero_dead(), "Die Sonne nimmt nie das letzte Leben");
}

// In der Tagesform und in der Nacht brennt nichts.
void check_no_sun(ArtFixture& f) {
    again(f);
    int burn = 0, health = 0;
    check(next_burn(f, 9, burn, health) >= 9 && burn == 0, "Die Tagesform brennt nicht");
    const double clock = f.s->time();
    f.s->restore_time(clock + 15 * kHour);
    f.make(1022, 0);
    check(next_burn(f, 9, burn, health) >= 9 && burn == 0, "Bei Nacht brennt die Nachtform nicht");
    f.s->restore_time(clock);
}

// Im Verlies scheint keine Sonne, auch am Tag: kein Brand (0x63D260), und der Blutrausch steigt (0x63D180).
void check_dungeon(ArtFixture& f) {
    again(f);
    f.make(1022, 0);
    f.s->game().place_hero(game::CellPos{4826, 385, 0});
    const game::SectorData* sector = f.s->store().get(4826 >> 6, 385 >> 6);  // lädt den Sektor
    check(sector && sector->ls.sector.dungeon, "Sektor von 4826,385 ist ein Verlies");
    int burn = 0, health = 0;
    check(f.arts().night_form() && f.arts().bloodlust_strike(65) == 76, "Im Verlies steigt der Blutrausch auch am Tag");
    const double wait = next_burn(f, 9, burn, health);
    check(wait >= 9, "Im Verlies brennt sie nicht, Schaden " + std::to_string(burn));
}

// 0x56DB08..0x56DBA8: x wächst je Treffer auf (x + 10) 1,1 und gibt ⌊x d⌋ / 65 dazu, die Sonne setzt ihn auf 0.
void check_bloodlust(ArtFixture& f) {
    again(f);
    check(f.arts().bloodlust_strike(65) == 65 && f.arts().bloodlust() == 0, "Kein Blutrausch in der Tagesform");
    f.make(1022, 0);
    check(f.arts().bloodlust_strike(65) == 65 && f.arts().bloodlust() == 0, "Kein Blutrausch unter der Sonne");
    const double clock = f.s->time();
    f.s->restore_time(clock + 15 * kHour);
    check(f.arts().bloodlust_strike(65) == 76, "Erster Treffer bei Nacht: x 11, 65 werden 76");
    check(f.arts().bloodlust_strike(65) == 88, "Zweiter Treffer: x 23,1, 65 werden 88");
    for (int i = 0; i < 20; ++i) f.arts().bloodlust_strike(65);
    const double most = f.arts().bloodlust();
    check(most > 90 && most <= 110, "Er wächst nur bis 90, höchstens auf 110: " + num(most));
    f.run(4.0);
    check(f.arts().bloodlust() > 0 && f.arts().bloodlust() < most - 10,
          "Ohne Kampf fällt er um 5 je Sekunde, nach 4 s " + num(f.arts().bloodlust()));
    f.s->restore_time(clock);
}

// Mit der Nachtform endet auch das Gefolge der Erweckung (0x5307A6..0x530C9A).
void check_raised_fall(ArtFixture& f) {
    again(f);
    f.make(1022, 0);
    const uint32_t gob = f.goblin(2);
    f.combat().script_health(gob, 0);
    f.run(3.0);
    const game::Creature* corpse = f.creature(gob);
    f.recharge();
    if (corpse) f.arts().make(1034, 0, corpse->x, corpse->y, 0);
    for (long i = 0, n = ticks(15); i < n && f.arts().busy(); ++i) f.run(kDt);
    check(f.arts().summoned(1034).size() == 1, "1034: ein Erweckter steht");
    f.make(1023, 0);
    f.run(0.5);
    check(f.arts().summoned(1034).empty() && f.combat().fight(gob) && f.combat().fight(gob)->health <= 0,
          "1023: der Erweckte fällt mit der Nachtform");
}

// Sechs Teile von Set 42 verlängern die Nachtform um 1,4 D (0x5128D6), D = 1 auf Bronze.
void check_set_42(ArtFixture& f) {
    again(f);
    const GameData& g = f.s->data();
    const rules::SetIndex sets(g.sets);
    std::vector<uint32_t> worn;
    for (const uint32_t type : sets.pieces(42)) {
        const game::InventoryItem it = game::make_inventory_item(g, type);
        const int slot = rules::first_free_slot(6, f.ch().inventory().worn(), it.category, type, it.weapon_kind);
        if (slot >= 0) worn.push_back(f.ch().inventory().add_equipped(it, slot));
        f.ch().refresh();
    }
    const auto count = f.ch().set_counts().find(42);
    check(count != f.ch().set_counts().end() && count->second >= 6, "Set 42: sechs Teile angelegt");
    f.run(0.2);  // die Teile heben auch die Stufe von 1022, die Wartezeit wächst im nächsten Takt mit
    const HeroArt* change = game::find_art(f.ch(), 1022);
    const double expect = change ? 1.4 * (24 + 6 * (change->level + change->temp_level)) : 0;
    long held = 0;
    if (started(f.make(1022, 0)))
        for (const long n = ticks(200); held < n && f.arts().night_form(); ++held) f.run(kDt);
    const double lasted = double(held) * kDt;
    check(lasted > expect - 4 && lasted < expect + 0.1,
          "Set 42: die Nachtform hält " + num(lasted) + " von " + num(expect) + " s (Rest der Bewegung abgezogen)");
}

// Läuft die Zeit ab, ist sie wieder in der Tagesform, mit den Werten des Tages.
void check_runs_out(ArtFixture& f) {
    again(f);
    const int speed = f.ch().block().attack_speed;
    f.make(1022, 0);
    f.run(31.0);
    check(!f.arts().night_form() && f.ch().block().attack_speed == speed, "Nach 30 s endet die Nachtform von selbst");
}

// A weapon of this kind (Weapon.pak +0x1E) in the hand its kind belongs to, 0 without one.
uint32_t wield(ArtFixture& f, int kind) {
    const GameData& g = f.s->data();
    game::HeroInventory& inv = f.ch().inventory();
    for (const int slot : {rules::kLeftHand, rules::kRightHand})
        if (const uint32_t id = inv.equipped(slot)) {
            inv.pick_up(id);
            inv.stow_held();
        }
    for (uint32_t type = 1; type < g.items.size(); ++type) {
        const WeaponRecord* w = g.weapons.find(type);
        if (!w || int(w->weapon_kind) != kind || g.items[type].category() != rules::cat::Weapon) continue;
        const game::InventoryItem it = game::make_inventory_item(g, type);
        const int slot = rules::first_free_slot(6, inv.worn(), it.category, type, it.weapon_kind);
        if (slot < 0 || !inv.add_equipped(it, slot)) continue;
        f.ch().refresh();
        f.run(kDt);
        return type;
    }
    return 0;
}

enum class Form : uint8_t { Day, Night };

// What she is right now: creature type, weapon class of her motions, model and pieces.
void check_form(ArtFixture& f, Form form, uint32_t weapon, const std::string& when) {
    const bool night = form == Form::Night;
    const WeaponRecord* w = f.s->data().weapons.find(weapon);
    const int kind = w ? int(w->weapon_kind) : -1;
    const int32_t type = f.combat().hero_type();
    const std::string model = f.s->types().get(type).model;
    check(type == (night ? 7 : 6) && model.rfind(night ? "VLADY_N" : "VLADY_D", 0) == 0,
          when + ": type " + std::to_string(type) + ", model " + model);
    const game::FightPose pose = f.combat().hero_pose();
    check(pose.weapon_class == (night ? 0 : kind) && f.combat().hero().weapon_type == weapon,
          when + ": weapon class " + std::to_string(pose.weapon_class) + ", weapon " +
              std::to_string(f.combat().hero().weapon_type) + " still equipped");
    bool hair = false, hands = false, shimmer = true;
    for (const OutfitPiece& p : hero_outfit(f.s->data().items, uint32_t(type), scene::worn_slots(f.ch().inventory()))) {
        hair = hair || p.type == 4028;
        hands = hands || p.slot == rules::kLeftHand || p.slot == rules::kRightHand;
        shimmer = shimmer && p.shimmer;
    }
    check(hands != night && !(night && hair) && (!night || shimmer), when + ": pieces of the form");
}

// The motions of the night form are her own: stand 1, run 40, stance 14, attack 79 and the change 144 (0x5467A0).
void check_night_motions(ArtFixture& f) {
    const std::string model = f.s->types().get(7).model;
    check(f.models->preload(model, 0), "VLADY_N loads");
    scene::ActorModel* am = f.models->get(model, 0);
    if (!am) return;
    bool all = true;
    for (const int slot : {1, 14, 27, 40, 79, 144}) all = all && f.models->slot_motion(*am, slot) != nullptr;
    check(all, "VLADY_N has the motions of weapon class 0 and of the change");
}

// Type and claws follow the form (0x557040, 0x5467C9); damage, attack and skill stay those of the weapon (0x546F80).
void check_model_and_claws(ArtFixture& f) {
    again(f);
    check_night_motions(f);
    const uint32_t sword = wield(f, 1);
    check(sword != 0, "a sword in her hand: " + std::to_string(sword));
    check_form(f, Form::Day, sword, "day form");
    const auto day = f.ch().block().damage_max;
    f.recharge();
    f.arts().make(1022, 0, f.hero().x, f.hero().y, 0);
    f.run(0.5);
    int comets = 0;
    for (const game::ArtVisual& v : f.arts().visuals()) comets += v.art == 1022 ? 1 : 0;
    check(comets > 0 && f.combat().hero_type() == 6, "balls of light circle her before the change");
    for (int i = 0; i < 1200 && f.arts().busy(); ++i) f.run(kDt);
    check_form(f, Form::Night, sword, "1022");
    check(f.ch().block().damage_max == day, "the damage of the sword stays in the night form");
    f.make(1023, 0);
    check_form(f, Form::Day, sword, "1023");
}

// Time running out, with a bow: no shot from the claws (0x4E03AD), afterwards the bow is back.
void check_bow_and_time(ArtFixture& f) {
    again(f);
    const uint32_t bow = wield(f, 7);
    check(bow != 0 && f.combat().hero_ranged(), "a bow shoots by day");
    f.make(1022, 0);
    check_form(f, Form::Night, bow, "1022 with a bow");
    check(!f.combat().hero_ranged(), "the night form does not shoot");
    const uint32_t gob = f.goblin(2);
    check(f.combat().reach_to(gob) > 0, "reach of the claws " + std::to_string(f.combat().reach_to(gob)));
    f.run(32.0);
    check(!f.arts().night_form(), "the time is over");
    check_form(f, Form::Day, bow, "time over");
}

}  // namespace

SACRED_TEST_DATA(combat_night_model) {
    ArtFixture f(game_dir, 6);
    check_model_and_claws(f);
    check_bow_and_time(f);
}

SACRED_TEST_DATA(combat_night_form) {
    ArtFixture f(game_dir, 6);
    check_values(f);
    f.arts().learn_all();
    check_waits(f);
    check_sun(f);
    check_no_sun(f);
    check_dungeon(f);
    check_bloodlust(f);
    check_raised_fall(f);
    check_runs_out(f);
    check_set_42(f);
}
