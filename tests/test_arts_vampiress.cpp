// Vampirin: Wandlung, Beherrschung, Sturm, Bisse, Klauensprung, Todeskuss und die Regel von Tag und Nacht
// (engine/game/arts_vampiress.cpp).
#include "art_fixture.h"

namespace {

// Zurück auf den Platz, dann die Wandlung: die Nachtkünste gehen.
void night(ArtFixture& f) {
    again(f);
    f.make(1022, 0);
}

void check_learned(ArtFixture& f) {
    check(f.ch().arts().size() == 2, "neues Spiel: 1022 und 1023, gefunden " + std::to_string(f.ch().arts().size()));
    f.arts().learn_all();
    for (const int id : {1022, 1023, 1024, 1025, 1028, 1029, 1030, 1031, 1032, 1033})
        check(game::find_art(f.ch(), uint16_t(id)) != nullptr && game::art_style(id) != game::ArtStyle::None,
              "gelernt und umgesetzt: " + std::to_string(id));
}

// Am Tag gehen die Nachtkünste nicht, die Wandlung öffnet sie.
void check_day_rules(ArtFixture& f) {
    const uint32_t gob = f.goblin(1);
    check(!f.arts().night_form(), "am Tag keine Nachtform");
    check(f.make(1030, gob) == game::ArtOrder::Refused, "1030: Blutbiss am Tag abgelehnt");
    check(f.make(1038, gob) == game::ArtOrder::Refused, "1038: Kralle am Tag abgelehnt (0x51D840)");
    check(started(f.make(1024, gob)), "1024: Beherrschung am Tag");
    check(started(f.make(1022, 0)) && f.arts().night_form() && f.arts().effect_left(1022) > 20,
          "1022: Wandlung gibt die Nachtform für 24 + 6 L Sekunden");
    check(f.make(1022, 0) == game::ArtOrder::Refused, "1022: nicht in der Nachtform");
    check(f.make(1024, gob) == game::ArtOrder::Refused, "1024: die Tagesform geht nachts nicht");
    check(started(f.make(1023, 0)) && !f.arts().night_form(), "1023: zurück in die Tagesform");
}

// Eine neue Uhr zeigt 08:00; 15 Spielstunden später ist Nacht und die Wandlung hält doppelt so lange (0x5128C3).
void check_night_lasts_longer(ArtFixture& f) {
    night(f);
    const double by_day = f.arts().effect_left(1022);
    const double clock = f.s->time();
    f.s->restore_time(clock + 15 * 60 * 60 / game::kGameSecondsPerSecond);
    night(f);
    const double by_night = f.arts().effect_left(1022);
    check(by_night > by_day * 1.9, "1022 nachts: " + std::to_string(by_day) + " s am Tag, " + std::to_string(by_night));
    f.s->restore_time(clock);
}

void check_blood_bite(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(1);
    check(started(f.make(1030, gob)) && f.arts().strikes() == 1 && f.lost(gob) > 0,
          "1030: Blutbiss in der Nachtform, Schaden " + std::to_string(f.lost(gob)));
    check(f.arts().held_left(gob) > 1.0, "1030: das Ziel steht");
}

void check_mastery(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(2);
    check(started(f.make(1025, gob)) && f.arts().held_left(gob) > 10,
          "1025: Beherrschung " + num(f.arts().held_left(gob)));
}

void check_storm(ArtFixture& f) {
    night(f);
    const double x0 = f.hero().x;
    check(started(f.make(1029, 0)), "1029: Sturm");
    check(f.hero().x - x0 > 40, "1029: sie steht am Punkt, " + num(f.hero().x - x0));
}

void check_master_bite(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(1);
    check(started(f.make(1031, gob)) && f.arts().converted(gob), "1031: Meisterbiss macht den Goblin zum Freund");
}

void check_claw_leap(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(3);
    check(started(f.make(1032, gob)) && f.arts().strikes() >= 1,
          "1032: Klauensprung trifft, Schläge " + std::to_string(f.arts().strikes()));
}

void check_death_kiss(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(1);
    check(started(f.make(1033, gob)), "1033: Todeskuss");
    f.run(4.0);
    check(f.lost(gob) > 0, "1033: der Fluch blutet, Schaden " + std::to_string(f.lost(gob)));
}

// Der Wolf des Tages (1026): ein Wolf, Typ 588, Gefolge, Stufe ⌊0,4 l + 2⌋. Gibt die Wölfe zurück.
std::vector<uint32_t> check_day_wolf(ArtFixture& f) {
    again(f);
    check(game::find_art(f.ch(), 1026) != nullptr && game::find_art(f.ch(), 1027) != nullptr &&
              game::find_art(f.ch(), 1034) != nullptr && game::find_art(f.ch(), 1035) != nullptr &&
              game::find_art(f.ch(), 1036) != nullptr && game::find_art(f.ch(), 1037) != nullptr,
          "1026, 1027, 1034 bis 1037 sind gelernt und umgesetzt");
    check(f.make(1027, 0) == game::ArtOrder::Refused, "1027: Wolfsruf der Nacht geht am Tag nicht");
    check(started(f.make(1026, 0)), "1026: Wolfsruf am Tag");
    f.run(2.0);
    std::vector<uint32_t> wolf = f.arts().summoned(1026);
    check(wolf.size() == 1, "1026: ein Wolf steht da");
    if (wolf.size() == 1) {
        const game::Creature* c = f.creature(wolf[0]);
        const game::CreatureFight* wf = f.combat().fight(wolf[0]);
        check(c && c->type == 588 && c->follows() && !f.combat().attackable(wolf[0]) && wf &&
                  wf->level == int(std::floor(0.4 * f.combat().hero_level() + 2.0)),
              "1026: Typ 588, Gefolge, Stufe " + std::to_string(wf ? wf->level : -1) + " (⌊0,4 l + 2⌋)");
    }
    return wolf;
}

// Der Wolf der Nacht (1027) ersetzt den des Tages: eines zugleich, Stufe ⌊0,4 l + 3⌋.
void check_night_wolf(ArtFixture& f, const std::vector<uint32_t>& wolf) {
    f.make(1022, 0);
    check(f.arts().summoned(1026).size() == 1, "der Wolf überlebt die Wandlung");
    check(started(f.make(1027, 0)), "1027: Wolfsruf bei Nacht");
    f.run(2.0);
    const std::vector<uint32_t> wolf2 = f.arts().summoned(1027);
    const game::CreatureFight* old_wolf = wolf.empty() ? nullptr : f.combat().fight(wolf[0]);
    check(wolf2.size() == 1 && f.arts().summoned(1026).empty() && old_wolf && old_wolf->health <= 0,
          "1027: ein neuer Wolf, der alte ist gestorben (eines zugleich)");
    if (wolf2.size() == 1) {
        const game::CreatureFight* wf = f.combat().fight(wolf2[0]);
        check(wf && wf->level == int(std::floor(0.4 * f.combat().hero_level() + 3.0)),
              "1027: Stufe " + std::to_string(wf ? wf->level : -1) + " (⌊0,4 l + 3⌋)");
    }
}

// Wolfsruf 1026 (Tag) und 1027 (Nacht), OpenSacred "1026 und 1027": ein Wolf (Typ 588) als Gefolge, Stufe
// ⌊0,4 l + ⌊k L⌋⌋ mit k 2,5 am Tag und 3,0 bei Nacht, eines zugleich.
void check_wolf_call(ArtFixture& f) {
    check_night_wolf(f, check_day_wolf(f));
}

// Erweckung 1034: eine Leiche steht als Gefolge auf, Stufe ⌊3 L + 0,4 l⌋, höchstens 2 (27 + 3 L) s.
void check_raise_dead(ArtFixture& f) {
    night(f);
    const uint32_t gob = f.goblin(2);
    f.combat().script_health(gob, 0);
    f.run(3.0);
    const game::Creature* corpse = f.creature(gob);
    check(corpse && f.combat().fight(gob) && f.combat().fight(gob)->health <= 0, "eine Leiche liegt da");
    const double cx = corpse ? corpse->x : 0, cy = corpse ? corpse->y : 0;
    f.recharge();
    const game::ArtOrder raise = f.arts().make(1034, 0, cx, cy, 0);
    for (double d = 0; d < 15 && f.arts().busy(); d += kDt) f.run(kDt);
    check(started(raise),
          std::string("1034: Erweckung auf die Leiche beim Punkt (") + game::art_order_name(raise) + ")");
    const game::CreatureFight* rf = f.combat().fight(gob);
    corpse = f.creature(gob);
    check(rf && rf->health > 0 && corpse && corpse->follows() && !corpse->hostile && !f.combat().attackable(gob) &&
              rf->level == int(std::floor(3.0 + 0.4 * f.combat().hero_level())),
          "1034: die Leiche steht als Gefolge auf, Stufe " + std::to_string(rf ? rf->level : -1) + " (⌊3 L + 0,4 l⌋)");
    check(f.arts().summoned(1034).size() == 1, "1034: unter den Gerufenen geführt");
    // Am Tag endet die Nachtform (24 + 6 L) vor der Wirkung 29 (2 (27 + 3 L)), und mit ihr der Erweckte (0x5307A6).
    f.run(31.0);
    rf = f.combat().fight(gob);
    check(rf && rf->health <= 0 && f.arts().summoned(1034).empty() && !f.arts().night_form(),
          "1034: mit der Nachtform fällt der Erweckte, Leben 0");
}

// Jeder Schlag der Blutfledermaus gibt dem Helden die Hälfte seines Schadens zurück.
void check_blood_bat_heals(ArtFixture& f, uint32_t bat) {
    const uint32_t gob = f.goblin(3);
    f.ch().set_health(20);
    f.combat().script_attack(bat, gob);
    f.run(6.0);
    const int gained = f.ch().health() - 20;
    check(f.lost(gob) > 0 && f.ch().health() >= (std::min)(f.ch().max_health(), 20 + f.lost(gob) / 2 - 8),
          "1035: die Blutfledermaus schlägt (Schaden " + std::to_string(f.lost(gob)) +
              ") und heilt ihn um die Hälfte (Gewinn " + std::to_string(gained) + ")");
}

// Fledermäuse 1035: bei Nacht neben ihr, Typ 594, Gefolge; Zahl 5 L, die ältesten darüber hinaus sterben.
void check_blood_bats(ArtFixture& f) {
    night(f);
    for (int i = 0; i < 7; ++i) check(started(f.make(1035, 0)), "1035: Blutfledermaus " + std::to_string(i + 1));
    f.run(0.5);
    const std::vector<uint32_t> bats = f.arts().summoned(1035);
    check(bats.size() == 5, "1035: höchstens 5 L = 5 Fledermäuse (" + std::to_string(bats.size()) + ")");
    if (bats.empty()) return;
    const game::Creature* b = f.creature(bats[0]);
    check(b && b->type == 594 && b->follows() && !f.combat().attackable(bats[0]) &&
              f.combat().fight(bats[0])->level >= f.combat().hero_level(),
          "1035: Typ 594, Gefolge, nicht angreifbar, Stufe mindestens die des Helden");
    check_blood_bat_heals(f, bats[0]);
}

// Fledermäuse 1036 und 1037: Zahl ⌊(34 L + 8) / (7 L + 35)⌋, Typ 595 und 596, Gefolge.
void check_other_bats(ArtFixture& f) {
    night(f);
    check(started(f.make(1036, 0)) && started(f.make(1036, 0)), "1036: zweimal gerufen");
    f.run(0.5);
    std::vector<uint32_t> bats = f.arts().summoned(1036);
    const game::Creature* b36 = bats.empty() ? nullptr : f.creature(bats[0]);
    check(bats.size() == 1 && b36 && b36->type == 595, "1036: Typ 595, auf Stufe 1 höchstens eine (⌊42 / 42⌋)");
    check(started(f.make(1037, 0)), "1037: Wächterfledermaus");
    f.run(0.5);
    bats = f.arts().summoned(1037);
    const game::Creature* b37 = bats.empty() ? nullptr : f.creature(bats[0]);
    check(bats.size() == 1 && b37 && b37->type == 596 && b37->follows(), "1037: Typ 596, Gefolge");
}

// Tötet das Gefolge, bekommt der Held Erfahrung und Beute (0x533CD2..0x533D07, Liste +0x39C). Steht zuletzt, der
// Kill verschiebt den Zufall der anderen Prüfungen.
void check_follower_kill(ArtFixture& f) {
    night(f);
    check(started(f.make(1027, 0)), "1027: Wolfsruf für die Tötung");
    f.run(2.0);
    const std::vector<uint32_t> wolf = f.arts().summoned(1027);
    if (wolf.empty()) return check(false, "1027: ein Wolf für die Tötung");
    const uint32_t prey = f.goblin(2), before = f.ch().experience();
    f.combat().ensure(prey)->health = 1;
    f.combat().script_attack(wolf[0], prey);
    f.run(8.0);
    check(f.ch().experience() > before, "Tötung durch den Wolf gibt dem Helden Erfahrung");
}

}  // namespace

SACRED_TEST_DATA(combat_arts_vampiress) {
    ArtFixture f(game_dir, 6);
    check_learned(f);
    check_day_rules(f);
    check_blood_bite(f);
    check_mastery(f);
    check_storm(f);
    check_master_bite(f);
    check_claw_leap(f);
    check_death_kiss(f);
    check_wolf_call(f);
    check_raise_dead(f);
    check_blood_bats(f);
    check_other_bats(f);
    check_follower_kill(f);
    check_night_lasts_longer(f);
}
