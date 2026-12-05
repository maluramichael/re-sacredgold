// Kampf im Spiel (engine/game/combat, docs/module-combat.md) gegen die echten Spieldaten (GOG 2.28), ohne Fenster,
// mit festem Zufallsstart: der Held tötet Kreaturen in der Zahl Schläge, die die Regeln ergeben, Kreaturen greifen
// an, Erfahrung, Stufenaufstieg, Beute am Boden, Tod und Rückkehr des Helden, Regeneration, Heiltrank, Töne.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/ground_items.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "model/mdl.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/item_rules.h"
#include "scene/actor_models.h"
#include "scene/ground_scene.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

constexpr double kDt = 1.0 / 60.0;

// Sitzung der Seraphim mit Kampfbewegungen aus models.pak; der Held steht auf dem Platz vor der Kapelle (Ebene 0).
struct Fixture {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<ModelPak> pak;
    std::unique_ptr<scene::ActorModels> models;
    explicit Fixture(const std::string& dir, uint32_t seed, int difficulty = 0) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.difficulty = difficulty;
        cfg.seed = seed;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        s->load_all();
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        models = std::make_unique<scene::ActorModels>(*pak);
        models->set_motion_table(&s->data().motions);
        s->combat().set_motion_lookup(scene::fight_motion_lookup(*models, s->types()));
        s->game().place_hero(game::CellPos{3237, 2527, 0});
    }
    game::Combat& combat() { return s->combat(); }
    const game::Hero& hero() { return s->game().hero(); }
    void run(double seconds) {
        for (int i = 0, n = int(seconds / kDt + 0.5); i < n; ++i) s->update(kDt);
    }
    // Kreatur auf einer begehbaren Zelle etwa cells Zellen vom Helden mit freier Sichtlinie.
    uint32_t spawn(int32_t type, bool hostile, int cells) {
        const game::Hero& h = hero();
        game::Terrain& t = s->terrain();
        for (int r = cells; r < cells + 6; ++r)
            for (int k = 0; k < 8; ++k) {
                static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
                const int cx = h.cell_x() + dx[k] * r, cy = h.cell_y() + dy[k] * r;
                if (!t.walkable(cx, cy, 0)) continue;
                if (!game::straight_line(t, game::CellPos{cx, cy, 0}, game::CellPos{h.cell_x(), h.cell_y(), -1}, nullptr))
                    continue;
                game::Creature c;
                c.type = type;
                c.hostile = hostile;
                c.flags = hostile ? 1u : 0x40u;
                c.flags_set = true;
                c.origin = game::Origin::Script;
                c.x = c.home_x = game::cell_center_units(cx);
                c.y = c.home_y = game::cell_center_units(cy);
                c.floor = c.home_floor = 0;
                return s->population().add_creature(c).id;
            }
        return 0;
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id && !c.gone) return &c;
        return nullptr;
    }
    // Alle anderen wachen Kreaturen um den Helden aus dem Weg (sie würden mitkämpfen oder fliehen).
    void clear_around(double radius) {
        const game::Hero& h = hero();
        for (game::Creature& c : s->population().creatures())
            if (std::fabs(c.x - h.x) < radius && std::fabs(c.y - h.y) < radius) c.gone = true;
        s->population().compact();
    }
};

std::map<game::CombatEvent::Kind, int> count_events(const std::vector<game::CombatEvent>& ev) {
    std::map<game::CombatEvent::Kind, int> m;
    for (const game::CombatEvent& e : ev) ++m[e.kind];
    return m;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Ohne Spieldaten

SACRED_TEST(combat_ground_items) {
    game::GroundItems g;
    game::GroundItem a;
    a.type = 1712;
    a.x = 100;
    a.y = 100;
    const uint32_t ia = g.add(a).id;
    game::GroundItem b;
    b.kind = game::GroundItem::Kind::Gold;
    b.type = 5132;
    b.gold = 20;
    b.x = 160;
    b.y = 100;
    const uint32_t ib = g.add(b).id;
    check(ia == 1 && ib == 2 && g.present() == 2, "Kennungen ab 1, zwei am Boden");
    check(g.nearest(150, 100, 0, 30) && g.nearest(150, 100, 0, 30)->id == ib, "nächster im Umkreis");
    check(g.nearest(150, 100, 1, 100) == nullptr, "andere Ebene zählt nicht");
    check(g.take(ib) && !g.take(ib) && g.present() == 1, "Aufheben einmal");
    g.compact();
    check(g.items().size() == 1 && g.add(b).id == 3, "compact löscht, Kennungen bleiben eindeutig");
    check(scene::GroundScene::flight_height(0) == 0 && scene::GroundScene::flight_height(1.31) < 1.0 &&
              scene::GroundScene::flight_height(0.65) > 60.0,
          "Flug: 190 Einheiten/s hoch, Schwerkraft 290,81, nach 1,31 s am Boden (Gipfel 62)");
    check(game::Combat::type_size(1, true) == 100 && game::Combat::type_size(2, false) == 120 &&
              game::Combat::type_size(4, true) == 110 && game::Combat::type_size(4, false) == 80 &&
              game::Combat::type_size(512, false) == 130 && game::Combat::type_size(52, false) == 480,
          "Größen für die Reichweite (0x4DBC60): Seraphim 100, Gladiator 120, Dunkelelfe 80/110, sonst 130");
}

// ---------------------------------------------------------------------------------------------------------------
// Mit Spieldaten

SACRED_TEST(combat_motions) {
    Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    ModelPak pak(vfs.require("PAK/models.pak"));
    scene::ActorModels am(pak);
    am.set_motion_table(&gd.motions);
    // MOTIONS.PAK Satz = Ordinalzahl der Bewegung: Satz +0x66 gleich MotionDesc +0xA0 in models.pak.
    int same = 0, total = 0;
    for (uint32_t i = pak.model_count() + 1; i < pak.count() && total < 400; i += 7) {
        const MdlEntry& e = pak.entry(i);
        if (e.data_size == 0) continue;
        const uint32_t ordinal = i - pak.model_count();
        if (ordinal >= gd.motions.size()) continue;
        float v = 0;
        pak.pak().read(e.offset + 0xA0, &v, 4);
        ++total;
        if (v == gd.motions[ordinal].hit_fraction(0)) ++same;
        else if (total < 60) {
            float sp = 0, f0 = 0;
            pak.pak().read(e.offset + 0x9C, &sp, 4);
            pak.pak().read(e.offset + 0x80, &f0, 4);
            const MotionParams& mp = gd.motions[ordinal];
            std::printf("     DIAG ord %u %s: desc hit %.4f sp %.4f f0 %.4f | pak idx %u/%u hit %.4f sp %.4f f0 %.4f\n", ordinal,
                        e.name.c_str(), v, sp, f0, mp.index, mp.index2, mp.hit_fraction(0), mp.speed_factor(), mp.floats_46[0]);
        }
    }
    check(total > 300 && same == total,
          fmt("MOTIONS.PAK Satz o = Bewegung o: Trefferzeitpunkt +0x66 gleich MotionDesc +0xA0 in %d von %d", same, total));
    const int sera = pak.find("SERAPHIM");
    check(sera >= 0, "SERAPHIM in models.pak");
    // Waffe der Seraphim: Klinge der Vorlage, Waffenart wählt die Plätze.
    const game::MotionTiming atk = am.fight_timing("SERAPHIM", game::FightMotion::Attack, 9, 0);
    const game::MotionTiming hit = am.fight_timing("SERAPHIM", game::FightMotion::Hit, 0, 0);
    const game::MotionTiming die = am.fight_timing("SERAPHIM", game::FightMotion::Death, 0, 174);
    const game::MotionTiming run = am.fight_timing("SERAPHIM", game::FightMotion::Run, 0, 0);
    const int slot = am.fight_slot(pak.entry(uint32_t(sera)), game::FightMotion::Attack, 9, 0);
    std::printf("     Seraphim: Angriff Platz %d %.3f s Treffer %.3f Faktor %.3f; Treffer %.3f s; Tod %.3f s; Laufen %.3f s "
                "Füße %.3f/%.3f\n",
                slot, atk.duration, atk.hit, atk.speed, hit.duration, die.duration, run.duration, run.feet[0], run.feet[1]);
    check(atk.valid && atk.duration > 0.3 && atk.hit > 0.05f && atk.hit < 0.95f,
          "Angriffsbewegung der Seraphim mit Trefferzeitpunkt aus MOTIONS.PAK");
    check(hit.valid && die.valid && run.valid, "Treffer (175), Tod (174) und Laufen vorhanden");
    const game::MotionTiming wolf = am.fight_timing("WOLF", game::FightMotion::Attack, 0, 0);
    std::printf("     Wolf: Angriff %.3f s Treffer %.3f Faktor %.3f\n", wolf.duration, wolf.hit, wolf.speed);
    check(wolf.valid && wolf.hit > 0, "Angriffsbewegung des Wolfs");
    // Wie viele Typen der Beute haben ein Modell? (Darstellung am Boden)
    int with = 0, items = 0;
    for (uint32_t t : {1712u, 5132u, 5133u, 5056u, 5171u, 1715u, 3809u, 7901u}) {
        ++items;
        const std::string name = gd.items[t].name();
        if (!name.empty() && pak.find(name) >= 0) ++with;
        std::printf("     Typ %u: Modell \"%s\" %s\n", t, name.c_str(), pak.find(name) >= 0 ? "da" : "fehlt");
    }
    check(with > 0, fmt("Beutetypen mit Modell: %d von %d", with, items));
}

SACRED_TEST(combat_hero_kills) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const game::HeroFight& hf = cb.hero();
    std::printf("     Seraphim: Stufe %d, Leben %d, A %.2f D %.2f, phys %.2f-%.2f, Tempo %d, Waffe %u Klasse %d Profil %u, "
                "Tränke %zu, Gold %u\n",
                hf.level, hf.health, hf.block.attack, hf.block.defense, hf.block.damage_min[0], hf.block.damage_max[0],
                hf.block.attack_speed, hf.weapon_type, hf.weapon_class, hf.weapon_profile, hf.potions.size(), hf.gold);
    check(hf.health == 119 && hf.block.attack_speed == 154, "Heldin aus der Vorlage: Leben 119, Tempo 154 (rules_heroes)");
    // Hase (Wildtier, greift nicht an): steht still, damit der Test die Schläge zählt.
    const uint32_t hare = f.spawn(516, false, 3);
    check(hare != 0, "Hase neben der Heldin");
    f.creature(hare)->fighting = true;  // die KI hält ihn fest (Testhilfe)
    game::CreatureFight* hfight = cb.ensure(hare);
    check(hfight && hfight->attackable && !hfight->hostile, "Hase ist angreifbar, aber nicht feindlich");
    const int hare_health = hfight->health;
    const rules::CombatBlock hare_block = hfight->block;
    // Nachrechnung mit den Regeln: gleicher Zufall, gleiche Blöcke, Schläge bis zum Tod.
    rules::Random r = cb.random();
    int left = hare_health, expect = 0, expect_hits = 0;
    while (left > 0 && expect < 100) {
        rules::StrikeContext ctx;
        ctx.attacker_player = true;
        const rules::StrikeResult res = rules::resolve_strike(cb.balance(), r, hf.block, hare_block, ctx);
        ++expect;
        if (res.hit) {
            ++expect_hits;
            left -= res.damage;
        }
    }
    check(cb.attack_until_dead(hare), "Angriff auf den Hasen");
    const uint64_t strikes0 = cb.stats().hero_strikes;
    double t = 0;
    while (cb.fight(hare) && cb.fight(hare)->phase != game::CreatureFight::Phase::Dying &&
           cb.fight(hare)->phase != game::CreatureFight::Phase::Dead && t < 30) {
        f.s->update(kDt);
        t += kDt;
    }
    const int strikes = int(cb.stats().hero_strikes - strikes0);
    std::printf("     Hase: Stufe %d, Leben %d, tot nach %d Schlägen (%d Treffer) in %.2f s; Regeln: %d Schläge\n",
                hfight->level, hare_health, strikes, int(cb.stats().hero_hits), t, expect);
    check(cb.fight(hare) && strikes == expect,
          fmt("Hase stirbt nach %d Schlägen, wie die Regeln mit gleichem Zufall (%d)", strikes, expect));
    // Schlagfolge: Tempo 154 -> etwa 0,87 s (fight.md: gesehen 0,78 bis 0,92 s je Schlag).
    const double per = t / std::max(1, strikes);
    check(per > 0.5 && per < 1.4, fmt("Abstand der Schläge %.2f s (Original gesehen 0,78 bis 0,92 s)", per));
    // Leiche: Todesbewegung, dann liegt sie, nach 20 s weg.
    f.run(3.0);
    check(cb.fight(hare) && cb.fight(hare)->phase == game::CreatureFight::Phase::Dead &&
              cb.pose(hare).action == game::FightPose::Action::Dead,
          "nach der Todesbewegung liegt die Leiche");
    f.run(18.0);
    check(f.creature(hare) == nullptr, "die Leiche ist nach 20 s verschwunden (fight.md \"The bodies' end\")");
    const auto ev = count_events(cb.take_events());
    check(ev.count(game::CombatEvent::Kind::Swing) && ev.count(game::CombatEvent::Kind::Woosh) &&
              ev.count(game::CombatEvent::Kind::Death) && ev.count(game::CombatEvent::Kind::Experience),
          "Ereignisse: Schlag, Woosh, Tod, Erfahrung");
}

SACRED_TEST(combat_creature_attacks) {
    Fixture f(game_dir, 7);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Feindlicher Wolf in 6 Zellen (etwa 320 Einheiten): bemerkt die stehende Heldin (bis 800), kommt heran, beißt.
    const uint32_t wolf = f.spawn(512, true, 6);
    check(wolf != 0, "Wolf in der Nähe");
    const int h0 = cb.hero().health;
    double t = 0, engaged_at = -1, first_strike = -1;
    while (t < 20 && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
        const game::CreatureFight* wf = cb.fight(wolf);
        if (wf && engaged_at < 0 && wf->phase != game::CreatureFight::Phase::Idle) engaged_at = t;
        if (cb.stats().creature_strikes > 0 && first_strike < 0) first_strike = t;
        if (cb.stats().creature_hits >= 3) break;
    }
    const game::CreatureFight* wf = cb.fight(wolf);
    std::printf("     Wolf: Stufe %d, Leben %d, A %.2f, bemerkt nach %.2f s, erster Biss nach %.2f s, %llu Bisse, %llu "
                "Treffer, Schaden %lld, Heldin %d -> %d\n",
                wf ? wf->level : 0, wf ? wf->health : 0, wf ? wf->block.attack : 0.0f, engaged_at, first_strike,
                (unsigned long long)cb.stats().creature_strikes, (unsigned long long)cb.stats().creature_hits,
                (long long)cb.stats().damage_taken, h0, cb.hero().health);
    check(engaged_at >= 0 && engaged_at < 0.5, "der Wolf bemerkt die Heldin beim Umsehen (alle 0,3 s, bis 800)");
    check(first_strike > 0 && cb.stats().creature_strikes >= 3, "er kommt heran und beißt");
    check(cb.stats().creature_hits >= 1 && cb.hero().health < h0 && cb.stats().damage_taken >= h0 - cb.hero().health,
          "Bisse ziehen der Heldin Leben ab");
    check(f.creature(wolf) && f.creature(wolf)->fighting, "die KI des Wolfs ruht, der Kampf führt");
    const game::Creature* wc = f.creature(wolf);
    const double d = std::hypot(wc->x - f.hero().x, wc->y - f.hero().y);
    check(d <= cb.reach_to(wolf) + 15.0 + 1.0,
          fmt("er steht im Band R + 15 (Abstand %.0f, R %d)", d, cb.reach_to(wolf)));
    // Heldin schlägt zurück, bis er tot ist.
    cb.attack_until_dead(wolf);
    t = 0;
    while (t < 30 && cb.fight(wolf) && cb.fight(wolf)->phase != game::CreatureFight::Phase::Dying &&
           cb.fight(wolf)->phase != game::CreatureFight::Phase::Dead && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    check(!cb.hero_dead() && cb.fight(wolf) && cb.fight(wolf)->phase >= game::CreatureFight::Phase::Dying,
          fmt("die Heldin tötet den Wolf in %.1f s (Leben %d)", t, cb.hero().health));
}

SACRED_TEST(combat_experience_loot) {
    Fixture f(game_dir, 99);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const int max0 = cb.hero_max_health();
    // Erfahrung je Tötung gleich rules::kill_experience.
    const uint32_t gob = f.spawn(76, true, 3);
    game::CreatureFight* gf = cb.ensure(gob);
    rules::KillContext k;
    k.creature_level_bronze = gf->level;
    k.hero_level = 1;
    k.exp_a = f.s->data().creatures.find(76)->exp_a;
    k.exp_b = f.s->data().creatures.find(76)->exp_b;
    const uint32_t expect_xp = rules::kill_experience(cb.balance(), k);
    cb.attack_until_dead(gob);
    double t = 0;
    while (t < 40 && cb.fight(gob) && cb.fight(gob)->phase < game::CreatureFight::Phase::Dying && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    std::printf("     Goblinkrieger Stufe %d: Erfahrung %u (Regeln %u), Heldin Leben %d\n", gf->level,
                cb.hero().experience, expect_xp, cb.hero().health);
    check(cb.hero().experience == expect_xp && expect_xp > 0,
          fmt("Erfahrung nach rules::kill_experience: %u", cb.hero().experience));
    // Stufenaufstieg: knapp unter die Grenze von Stufe 1, dann eine Tötung.
    cb.add_experience(rules::experience_for_level(1) - cb.hero().experience - 1);
    check(cb.hero().level == 1, "knapp unter 300 noch Stufe 1");
    const uint32_t gob2 = f.spawn(76, true, 3);
    cb.attack_until_dead(gob2);
    t = 0;
    while (t < 40 && cb.fight(gob2) && cb.fight(gob2)->phase < game::CreatureFight::Phase::Dying && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    std::printf("     Stufe %d, Erfahrung %u, Höchstleben %d -> %d, Leben %d, Punkte %d/%d\n", cb.hero().level,
                cb.hero().experience, max0, cb.hero_max_health(), cb.hero().health, cb.hero().attribute_points,
                cb.hero().skill_points);
    check(cb.hero().level == 2 && cb.stats().level_ups == 1, "Stufe 2 nach der Tötung");
    check(cb.hero_max_health() > max0 && cb.hero().health == cb.hero_max_health(),
          "Höchstleben steigt, Leben voll (0x564D60)");
    check(cb.hero().attribute_points == 1 && cb.hero().skill_points >= 1, "ein Attributpunkt, Fertigkeitspunkte");
    // Beute: Goblins nacheinander, bis etwas fällt (0,35 je gewöhnlicher Kreatur).
    int kills = 2;
    while (f.s->ground_items().present() < 3 && kills < 40 && !cb.hero_dead()) {
        const uint32_t g = f.spawn(76, true, 3);
        if (!g) break;
        cb.attack_until_dead(g);
        t = 0;
        while (t < 40 && cb.fight(g) && cb.fight(g)->phase < game::CreatureFight::Phase::Dying && !cb.hero_dead()) {
            f.s->update(kDt);
            t += kDt;
        }
        ++kills;
        f.run(0.5);
        if (cb.hero().health < cb.hero_max_health() / 2) f.run(30);  // erholen
    }
    const game::GroundItems& gi = f.s->ground_items();
    int gold = 0, items = 0, potions = 0;
    bool near_corpse = true;
    for (const game::GroundItem& g : gi.items()) {
        if (g.kind == game::GroundItem::Kind::Gold) ++gold;
        else if (g.kind == game::GroundItem::Kind::Potion) ++potions;
        else ++items;
        near_corpse = near_corpse && g.from_creature != 0 && g.type != 0;
    }
    std::printf("     %d Tötungen, %zu Gegenstände am Boden (Gold %d, Tränke %d, Items %d), Stufe %d\n", kills, gi.present(),
                gold, potions, items, cb.hero().level);
    check(gi.present() >= 3 && near_corpse, "Beute fällt an den Leichen (rules::roll_drops)");
    check(!cb.hero_dead(), "die Heldin überlebt die Goblins");
}

SACRED_TEST(combat_hero_death) {
    Fixture f(game_dir, 5);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const uint32_t gold0 = cb.hero().gold;
    // Ein Goblinkrieger auf Stufe 40 ist zu stark für die Heldin auf Stufe 1.
    const uint32_t gob = f.spawn(76, true, 4);
    game::CreatureFight* gf = cb.ensure(gob);
    gf->level = 40;
    gf->block = rules::compute_creature_block(cb.balance(), *f.s->data().creatures.find(76), 40);
    gf->health = gf->block.max_health;
    double t = 0;
    while (t < 60 && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    std::printf("     Heldin stirbt nach %.1f s (%llu Treffer, Schaden %lld), Gold %u -> %u\n", t,
                (unsigned long long)cb.stats().creature_hits, (long long)cb.stats().damage_taken, gold0, cb.hero().gold);
    check(cb.hero_dead() && cb.stats().hero_deaths == 1, "die Heldin stirbt");
    check(cb.hero().gold == gold0 - gold0 / 20, "Goldverlust 1/20 auf Bronze (0x53E4A8): 5.000 -> 4.750");
    check(cb.hero_pose().action == game::FightPose::Action::Dying, "Todesbewegung");
    // Kreaturen lassen ab, die Heldin liegt 5 s und steht an ihrem Heimatpunkt (Startzelle) mit vollem Leben auf.
    f.run(4.0);
    check(cb.hero_dead() && cb.hero_pose().action == game::FightPose::Action::Dead, "nach 4 s liegt sie noch");
    check(cb.fight(gob)->phase == game::CreatureFight::Phase::Idle, "der Goblin lässt ab");
    f.run(1.2);
    const game::CellPos st = f.s->start_cell();
    check(!cb.hero_dead() && cb.hero().health == cb.hero_max_health() && f.hero().cell_x() == st.x &&
              f.hero().cell_y() == st.y && f.hero().floor == st.floor,
          fmt("nach 5 s an der Startzelle (%d, %d, %d) mit vollem Leben", f.hero().cell_x(), f.hero().cell_y(),
              f.hero().floor));
    const auto ev = count_events(cb.take_events());
    check(ev.count(game::CombatEvent::Kind::HeroDeath) == 1 && ev.count(game::CombatEvent::Kind::Respawn) == 1,
          "Ereignisse Tod und Rückkehr");
    check(cb.hero().level == 1 && cb.hero().experience == 0, "Stufe und Erfahrung bleiben");
}

SACRED_TEST(combat_regen_potion) {
    Fixture f(game_dir, 11);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Ein Wolf beißt ein paarmal, dann tötet ihn die Heldin.
    const uint32_t wolf = f.spawn(512, true, 3);
    double t = 0;
    while (t < 20 && cb.stats().creature_hits < 3 && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    cb.attack_until_dead(wolf);
    t = 0;
    while (t < 30 && cb.fight(wolf) && cb.fight(wolf)->phase < game::CreatureFight::Phase::Dying && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
    }
    const int max = cb.hero_max_health();
    const int h1 = cb.hero().health;
    check(!cb.hero_dead() && h1 < max, fmt("verletzt: %d von %d", h1, max));
    // Regeneration ohne Feind (RegNoEnemy 128): Wert 2 a3, Gewinn acc >> 12 je 4.096.
    f.run(10.0);
    const int h2 = cb.hero().health;
    const int value = 2 * cb.hero().block.attributes[rules::kPhysRegen];
    const double per_s = double(value) * 128.0 / 4096.0;
    std::printf("     Regeneration: %d -> %d in 10 s (Wert %d, Rate 128: etwa %.1f je Sekunde)\n", h1, h2, value, per_s);
    check(h2 > h1 && h2 - h1 <= int(per_s * 10.0 + 2), "Leben steigt mit der Regeneration der Regeln");
    // Heiltrank: Zähler aus dem Rucksack der Vorlage.
    const size_t potions = cb.hero().potions.size();
    check(potions >= 1, fmt("Tränke aus der Vorlage: %zu", potions));
    if (cb.hero().health >= max) {
        check(!cb.drink_potion(), "bei vollem Leben kein Trank");
    } else {
        const int before = cb.hero().health;
        check(cb.drink_potion() && cb.hero().health > before && cb.hero().potions.size() == potions - 1,
              fmt("Trank: %d -> %d", before, cb.hero().health));
    }
    // Voll: kein Trank wird verbraucht.
    f.run(60.0);
    const size_t p2 = cb.hero().potions.size();
    if (cb.hero().health >= max) check(!cb.drink_potion() && cb.hero().potions.size() == p2, "bei vollem Leben kein Trank");
}

SACRED_TEST(combat_sound_events) {
    Fixture f(game_dir, 3);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Schritte beim Laufen: Profil 103 (Seraphim, Typ 1), Gruppe Gras.
    cb.take_events();
    f.s->game().walk_to(game::cell_center_units(3237), game::cell_center_units(2537), 0);
    f.run(2.0);
    int steps = 0;
    uint32_t step_profile = 0;
    for (const game::CombatEvent& e : cb.take_events())
        if (e.kind == game::CombatEvent::Kind::Footstep) {
            ++steps;
            step_profile = e.profile;
        }
    std::printf("     Schritte in 2 s Laufen: %d, Profil %u\n", steps, step_profile);
    check(steps >= 2 && step_profile == 103, "Schritte der Seraphim mit Profil 103 (sound.md, Typen 1, 6, 7, 9)");
    // Kampfgeräusche: Wolf greift an.
    const uint32_t wolf = f.spawn(512, true, 3);
    std::map<int, int> groups;
    std::map<uint32_t, int> profiles;
    double t = 0;
    while (t < 15 && !cb.hero_dead()) {
        f.s->update(kDt);
        t += kDt;
        for (const game::CombatEvent& e : cb.take_events())
            if (e.profile) {
                ++groups[e.group];
                ++profiles[e.profile];
            }
        if (t > 4 && cb.fight(wolf) && cb.fight(wolf)->phase < game::CreatureFight::Phase::Dying) cb.attack_until_dead(wolf);
    }
    std::string list;
    for (const auto& p : profiles) list += fmt(" %u:%d", p.first, p.second);
    std::printf("     Tonprofile im Kampf:%s\n", list.c_str());
    check(groups[5] > 0 && (groups[1] > 0 || groups[2] > 0), "WOOSH (5) und HIT (1) bzw. PARADE (2) im Kampf");
    check(profiles.count(503) || profiles.count(500) || profiles.count(506), "Woosh nach Waffenklasse (503, 500, 506)");
}
