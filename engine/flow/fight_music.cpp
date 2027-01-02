// Kampfmusik, Kampfjingles und der Einmal-Strom von flow::Soundtrack (docs/module-audio.md "Kampf"), an der GOG-Exe
// gelesen: die Wägung 0x68BEA0, Kampfmusik 0x695E70, ihr Ende 0x697710, der Einmal-Strom 0x694FE0.
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/log.h"
#include "flow/area_music.h"
#include "flow/soundtrack.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/session.h"
#include "gamedata/music_table.h"

namespace sacred::flow {
namespace {

// Abstände in Bildpunkten bei Zoom 1 (vermutet: die Sätze des Originals messen auf dem Bildschirm).
constexpr double kEngagedPixels = 450.0;  // 0x68CB50
constexpr double kClosePixels = 500.0;    // 0x68D097
constexpr double kAroundPixels = 700.0;   // 0x89192C
constexpr double kThreatPixels = 800.0;   // 0x8961F8

std::string name_of(uint32_t id) {
    const char* n = music_name(id);
    return n ? n : "";
}

}  // namespace

// Das Original zählt aus den Anteilen der Bewegungen der letzten 16 Takte (0x679040): Feinde bis 450, höchstens zwei
// Stufen unter dem Helden, die gehen, laufen oder schlagen; Champions und Bosse immer (0x68CB29 bis 0x68CBAA). Die
// Engine nimmt dafür den Zustand dieses Augenblicks (vermutet gleichwertig): Kampfphase und Gang.
FoeSurvey survey_foes(const game::GameSession& s) {
    FoeSurvey f;
    if (!s.has_combat()) return f;
    const game::Combat& combat = s.combat();
    f.hero_level = combat.hero_level();
    f.difficulty = int(combat.difficulty());
    const game::Hero& hero = s.game().hero();
    const double hx = game::units_to_px_x(hero.x, hero.y), hy = game::units_to_px_y(hero.x, hero.y);

    struct Foe {
        int level;
        double distance;
        bool fighting;
    };
    std::vector<Foe> hostiles;
    int levels = 0, counted = 0;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || c.dead || c.floor != hero.floor) continue;
        const game::CreatureFight* cf = combat.fight(c.id);
        using Phase = game::CreatureFight::Phase;
        if (cf && (cf->phase == Phase::Dying || cf->phase == Phase::Dead)) continue;
        const double d = game::flat_length(game::units_to_px_x(c.x, c.y) - hx, game::units_to_px_y(c.x, c.y) - hy);
        const int level = cf ? cf->level : c.level;  // 0: noch nie im Kampf gewesen, Stufe offen
        if (d < kAroundPixels && level > 0) {
            levels += level;
            ++counted;
            f.highest = (std::max)(f.highest, level);
        }
        const bool hostile = cf ? cf->hostile : c.hostile;
        if (!hostile) continue;
        const bool attacking = cf && (cf->phase == Phase::Engaged || cf->phase == Phase::Strike);
        if (attacking || d < kThreatPixels) f.threat = true;
        const bool great = cf && (cf->block.champion || cf->block.boss);
        const bool active = attacking || c.stride != game::Stride::Stand;
        if (great ? d < kAroundPixels : d < kEngagedPixels && active && (level == 0 || level >= f.hero_level - 2))
            ++f.engaged;
        if (d < kAroundPixels)
            hostiles.push_back({level, d, (cf && cf->phase == Phase::Strike) || c.stride == game::Stride::Run});
    }
    if (counted) f.lead = double(levels) / counted - f.hero_level;
    for (const Foe& foe : hostiles) {
        if (!f.highest || foe.level != f.highest) continue;
        if (!foe.fighting)
            f.top_waiting = true;
        else
            f.top_fighting = true;
        if (foe.distance < kClosePixels) f.top_close = true;
    }
    return f;
}

void Soundtrack::combat(const std::vector<game::CombatEvent>& events) {
    for (const game::CombatEvent& e : events) {
        // Ereignis (1,2) des Originals: ein Schlag, der ankommt (0x531EE6).
        if (e.kind == game::CombatEvent::Kind::Hit || e.kind == game::CombatEvent::Kind::Parade) strike();
        if (e.kind == game::CombatEvent::Kind::HeroDeath) hero_death();
    }
}

// 0x6853DD: die Kampfmusik endet, in der Musikphase weicht die Musik, MUSIC_DEATH einmal und gezwungen.
void Soundtrack::hero_death() {
    if (!in_game_) return;
    end_fight();
    if (!ambient_) timer_ = kPeaceTurnNow;
    once(name_of(kMusicDeath), true, false);
}

bool Soundtrack::once_playing() {
    return out_ && jingle_ && out_->playing(jingle_);
}

// 0x694FE0(Stück, gezwungen, an der Skriptsteuerung vorbei): ein Strom über allem, einmal.
void Soundtrack::once(const std::string& track, bool forced, bool passes_control) {
    if (track.empty()) return;
    if (control_ > 0) {
        if (!passes_control) return;
        forced = true;
    }
    if (area_ == kMusicArenaIndoor || levels_.music <= 0.001f) return;
    if (!forced && (once_playing() || fight_ || !ambient_)) return;  // 0x695258, 0x6952C1
    if (forced) {                                                    // 0x6952CE bis 0x695318
        end_fight();
        if (!ambient_) timer_ = kPeaceTurnNow;
    }
    log_line("Musik: einmal %s", track.c_str());
    if (!out_ || fast_) return;
    if (jingle_) out_->stop(jingle_);
    jingle_track_ = track;
    jingle_ = out_->music(track, target(track), false);
}

bool Soundtrack::jingle_free() {
    return !once_playing();
}

// Eine Variante der Gruppe in Profil 1 oder 2, je zur Hälfte (0x68CDE4 und Verwandte); sie sperrt ihre Art.
void Soundtrack::jingle(uint32_t first, double& timer, double seconds) {
    if (!jingle_free()) return;
    const uint32_t profile = uint32_t(random_.below(2));
    once(name_of(first + 8 * profile + uint32_t(random_.below(8))), false, false);
    timer = seconds;
}

// Gefahr in der Musikphase (0x68CFFF, 0x68D263): der Jingle würde abgewiesen, also weicht erst die Musik. Er kommt
// nach again Sekunden über der Atmosphäre, und alle 10 s wird gefragt, ob der Kampf vorbei ist.
void Soundtrack::make_way_for_danger(double again) {
    if (!jingle_free() || area_ == kMusicVillageSiege) return;
    if (!ambient_) timer_ = kPeaceTurnNow;
    watch_ = true;
    danger_ = again;
    watch_timer_ = 10.0;
}

void Soundtrack::weigh(double dt, const FoeSurvey& foes) {
    const bool out = foes.engaged == 0 && !foes.threat;
    for (double* t : {&danger_, &normal_, &hard_, &hold_off_})
        if (*t > 0) *t -= dt;
    weigh_ += dt;
    if (watch_) {  // 0x68CBF6
        if (watch_timer_ > 0) {
            watch_timer_ -= dt;
        } else if (!out) {
            watch_timer_ = 10.0;
        } else {
            if (ambient_) timer_ = kPeaceTurnNow;  // die Musik kommt zurück
            watch_ = false;
        }
    }
    // Die ersten Gegner nach mehr als einer Minute Ruhe (0x68CC73 bis 0x68CE06).
    if (foes.engaged == 0) {
        quiet_ += dt;
    } else {
        if (quiet_ > 60.0 && area_ != kMusicVillageSiege && ambient_ && !fight_) {
            if (foes.engaged == 1)
                jingle(kJingleEasy, danger_, 30.0);
            else if (foes.engaged <= 3)
                jingle(kJingleNormal, normal_, 45.0);
            else
                jingle(kJingleHard, hard_, 60.0);
        }
        quiet_ = 0;
    }
    // Einmal je Sekunde, ohne Kampfmusik (0x68CE1A).
    if (!fight_ && weigh_ > 1.0) {
        // Gegner, die mindestens vier Stufen über dem Helden stehen (0x68CE5B bis 0x68D0F1).
        if (foes.highest >= foes.hero_level + 4 && foes.engaged >= 1) {
            if (foes.top_waiting && ambient_ && calm_ && danger_ <= 0) jingle(kJingleDanger, danger_, 45.0);
            if (foes.top_fighting) {
                if (ambient_ && calm_) {
                    if (hard_ <= 0) jingle(kJingleHard, hard_, 45.0);
                } else if (calm_) {
                    make_way_for_danger(5.0);
                } else if (jingle_free() && foes.top_close && foes.highest > foes.hero_level + 5) {
                    hold_off_ = 0;
                    start_fight(2);
                }
            }
        }
        weigh_numbers(foes);
        weigh_ = 0;
    }
    // Ende des Takts (0x68EA04): außerhalb des Kampfs kehrt die Ruhe ein, und die Kampfmusik endet.
    if (out) {
        if (fight_ && timer_ > kPeaceTurnSeconds) timer_ = kPeaceTurnAfterFight;  // 0x679018
        calm_ = true;
        end_fight();
    }
}

// Nach Zahl der Gegner und ihrem Stufenvorsprung (0x68D0F7 bis 0x68D55E).
void Soundtrack::weigh_numbers(const FoeSurvey& foes) {
    const int n = foes.engaged;
    const double lead = foes.lead;
    if (n < 1 || levels_.music <= 0.001f) return;
    const auto normal_jingle = [this] {
        if (!ambient_)
            make_way_for_danger(4.0);
        else if (normal_ <= 0)
            jingle(kJingleNormal, normal_, 60.0);
    };
    if (n < 3) {
        if (lead >= -1.0 && lead <= 1.0) {
            if (ambient_ && danger_ <= 0) jingle(calm_ ? kJingleDanger : kJingleEasy, danger_, 45.0);
        } else if (lead > 10.0) {
            level_test(foes);
        }
    } else if (n <= 5 && lead <= 2.0) {
        const bool roll = random_.below(2) != 0;
        if (!roll && n > 3)
            start_fight(0);
        else
            normal_jingle();
    } else if (n <= 5 && lead <= 10.0) {
        if (random_.below(2) != 0)
            start_fight(1);
        else
            normal_jingle();
    } else if (n <= 7 && lead <= 10.0) {
        if (random_.below(2) == 0) {
            start_fight(1);
        } else if (ambient_) {
            if (hard_ <= 0) jingle(kJingleHard, hard_, 60.0);
        } else {
            hold_off_ = 0;
            start_fight(2);
        }
    } else if (n <= 7) {
        level_test(foes);
    } else {
        start_fight(2);
    }
}

// Weit überlegene Gegner: MUSIC_WRONGLEVEL, wenn ihr Vorsprung über 10 plus 5 je Schwierigkeit liegt (0x68D497 bis
// 0x68D54F; dass die Schwierigkeit 0x182EE44 bei 0 mit Bronze beginnt, ist vermutet).
void Soundtrack::level_test(const FoeSurvey& foes) {
    hold_off_ = 0;
    if (foes.lead <= 10.0 + 5.0 * foes.difficulty) {
        start_fight(2);
    } else if (control_ <= 0) {
        crossfade(name_of(kMusicWrongLevel));  // geblendet, zählt als Kampfmusik
        fight_ = true;
    }
}

// 0x695E70: setzt hart ein, in voller Lautstärke; solange sie läuft, ruht der Wechsel.
void Soundtrack::start_fight(int kind) {
    if (hold_off_ > 0 || area_ == kMusicArenaIndoor || levels_.music <= 0.001f || control_ > 0) return;
    if (fight_ || ending_ || once_playing()) return;
    const std::string track = name_of(fight_track(kind, area_, random_));
    if (track.empty()) return;
    cut(track);
    fight_ = true;
}

// 0x697710: tagsüber in der Musikphase zurück zur Gebietsmusik, sonst zur Atmosphäre. Der Jingle JINGLE_FIGHT_OVER,
// den die Exe hier anfordert, kommt nie: der Einmal-Strom weist ab, solange die Kampfmusik noch gilt (0x6952C1).
void Soundtrack::end_fight() {
    if (!fight_ || levels_.music <= 0.001f) return;
    const bool back = day_ != game::DayPhase::Night && !ambient_ ? to_area_music() : to_ambient();
    if (!back) return;  // ohne Atmosphäre am Ort läuft sie weiter, nächster Versuch im nächsten Takt
    fight_ = false;
    ending_ = true;
    hold_off_ = kFightHoldOffSeconds;
}

}  // namespace sacred::flow
