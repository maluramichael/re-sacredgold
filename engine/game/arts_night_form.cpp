// Nachtform der Vampirin (Wirkung 22 von 1022): Dauer, Wartezeiten beim Wechsel, Brand in der Sonne, Blutrausch und
// Ende. Stellen der Exe je Funktion, Zusammenhang in docs/combat/nachtform.md.
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/clock.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/form_change.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"

namespace sacred::game {
namespace {

constexpr double kBurnEvery = 4.0;         // 500 je Sekunde bis 2000 (0x8910D0, 0x560A51)
constexpr float kBurnLeast = 0.03f;        // 0x891254
constexpr int kSkillVampirism = 20;        // Fertigkeit Vampirismus (0x560AF1)
constexpr double kSet42Stretch = 1.4;      // 0x8910AC
constexpr double kLustFall = 5.0;          // je Sekunde, im Kampf 1 (0x537E1C)
constexpr double kLustFallFighting = 1.0;  // ebenda
constexpr uint32_t kSmoke = 0xff302830u;   // dunkler Rauch, Farbe geschätzt
// The balls of light around her before the change, measured in gameplay footage (docs/combat/nachtform.md).
constexpr int kComets = 3;
constexpr int kCometSteps = 2;        // points per ball, so that its tail has no gaps
constexpr double kCometStep = 0.04;   // seconds between them
constexpr double kCometTurn = 5.0;    // radians per second
constexpr double kCometRing = 110.0;  // world units from her, down to a quarter at the change
constexpr double kPi = 3.14159265358979;

}  // namespace

std::vector<ArtVisual> change_comets(double x, double y, int floor, const FormClock& c) {
    std::vector<ArtVisual> out;
    const double change = kChangeAt * c.len;
    if (c.change != FormClock::Change::ToNight || c.t >= change) return out;
    for (int k = 0; k < kComets; ++k)
        for (int i = 0; i < kCometSteps; ++i) {
            const double at = c.t - i * kCometStep;
            if (at < 0) continue;
            const double angle = 2.0 * kPi * k / kComets + kCometTurn * at;
            const double ring = kCometRing * (1.0 - 0.75 * at / change);
            ArtVisual v;
            v.kind = ArtVisual::Kind::Bolt;
            v.x = x + ring * std::cos(angle);
            v.y = y + ring * std::sin(angle);
            v.lift = 45.0 + 35.0 * std::sin(1.7 * at + 2.1 * k);
            v.floor = floor;
            v.color = 0xffff4060u;
            v.radius = 10;
            v.art = kChangeArt;
            out.push_back(v);
        }
    return out;
}

ArtFx ran_out_fx(double x, double y, int floor) {
    ArtFx e;
    e.art = kChangeArt;
    e.role = ArtFx::Role::There;
    e.x = x;
    e.y = y;
    e.floor = floor;
    e.radius = 40;
    e.color = 0xffff8080u;
    return e;
}

bool HeroArts::night_form() const {
    return hero().hero_class() == rules::kVampiressNight || effect_left(kNightForm) > 0;
}

HeroArts::Effect* HeroArts::effect_of_night() {
    for (Effect& e : effects_)
        if (e.key == kNightForm) return &e;
    return nullptr;
}

// Jeder Wechsel setzt die Tagkünste auf ihre volle Wartezeit (0x557336..0x55756A hin, 0x5576F7..0x55792B zurück).
void HeroArts::reset_day_waits() {
    update_times();
    for (HeroArt& a : hero().mutable_arts())
        if (a.id == 1022 || a.id == 1024 || a.id == 1026 || a.id == 1028 || (a.id >= 1073 && a.id <= 1076))
            a.remaining = a.regeneration;
}

// 0x5128B3..0x512915: außerhalb des Tages doppelt so lang, mit sechs Teilen von Set 42 mal 1,4 D.
void HeroArts::enter_night_form(int level, double seconds) {
    reset_day_waits();
    if (day_phase(s_.day_minute()) != DayPhase::Day) seconds *= 2.0;
    const auto& sets = hero().set_counts();
    const auto worn = sets.find(42);
    if (worn != sets.end() && worn->second >= 6)
        seconds *= kSet42Stretch * double(rules::difficulty_factor(c_.difficulty()));
    Effect e;
    e.key = kNightForm;
    e.level = level;
    e.from = now_;
    e.until = now_ + seconds;
    e.next_strike = now_ + kBurnEvery;
    add_effect(e);
}

// The balls of light circle her until art 1022 changes her at half its motion.
void HeroArts::add_own_comets() {
    if (action_.acted) return;
    const Hero& h = s_.game().hero();
    for (const ArtVisual& v : change_comets(h.x, h.y, h.floor, form_clock())) visuals_.push_back(v);
}

FormClock HeroArts::form_clock() const {
    FormClock c;
    if (playing() && (action_.id == kNightForm || action_.id == kNightForm + 1)) {
        c.change = action_.id == kNightForm ? FormClock::Change::ToNight : FormClock::Change::ToDay;
        c.t = action_.t;
        c.len = action_.len;
    } else if (now_ - ran_out_at_ < kRanOutShown) {
        c.change = FormClock::Change::RanOut;
        c.t = now_ - ran_out_at_;
    }
    return c;
}

// Zurück in die Tagesform, gleich wodurch: die Erweckten fallen (0x5307A6..0x530C9A).
void HeroArts::leave_night_form() {
    effects_.erase(
        std::remove_if(effects_.begin(), effects_.end(), [](const Effect& e) { return e.key == kNightForm; }),
        effects_.end());
    apply_boost();
    reset_day_waits();
    end_summons(1034, 0);
}

// Die Zeit ist um: nur dann stehen der Ring und sein Ton um sie (0x587ED0, 0x5306A9), nicht bei 1022 und 1023.
void HeroArts::night_form_ran_out() {
    leave_night_form();
    ran_out_at_ = now_;
    const Hero& h = s_.game().hero();
    const ArtFx e = ran_out_fx(h.x, h.y, h.floor);
    fx(e.role, e.x, e.y, e.floor, e.radius, e.color, e.art);
    sound(kRanOutSound, h.x, h.y, h.floor);
}

// Tag (05:20 bis 20:20 ohne die Grenzen, 0x41BA60) und kein Verlies (0x63D260, 0x63D180).
bool HeroArts::sun_shines() const {
    if (day_phase(s_.day_minute()) != DayPhase::Day) return false;
    const Hero& h = s_.game().hero();
    const SectorData* sector = s_.store().peek(h.cell_x() >> 6, h.cell_y() >> 6);
    return !(sector && sector->ls.sector.dungeon);
}

// f = L / (L + S): L die Stufe von 1022, S die der Fertigkeit Vampirismus samt Boni (0x560AD2..0x560B4A).
float HeroArts::sun_burn_factor() const {
    int level = 1;
    if (const HeroArt* a = find_art(hero(), kNightForm)) level = level_of(*a);
    int skill = 0;
    for (const rules::SkillSlot& s : hero().block().skills)
        if (s.id == kSkillVampirism) skill = (std::min)(255, s.level);
    return float(level) / float(level + skill);
}

// 0x560A60..0x560BBE: im Erdgeschoss unter der Sonne ⌊⌊H / 5⌋ f²⌋ Leben, mindestens 1, nie das letzte.
void HeroArts::burn_in_the_sun() {
    const Hero& h = s_.game().hero();
    const int health = hero().health();
    if (h.floor != 0 || health <= 0 || !sun_shines()) return;
    const float f = sun_burn_factor();
    if (f <= kBurnLeast) return;
    const int fifth = health / 5;
    const int burn = (std::min)((std::max)(1, int(float(fifth) * f * f)), health - 1);
    if (burn > 0) c_.hero_burns(burn);
    fx_art_ = kNightForm;
    fx(ArtFx::Role::There, h.x, h.y, h.floor, 40, kSmoke);
    fx_art_ = 0;
}

// Treffer in der Nachtform (0x56DB08..0x56DBA8): der Blutrausch x wächst auf (x + 10) 1,1 bis über 90 und gibt
// ⌊x d⌋ / 65 Schaden dazu; unter der Sonne und in der Tagesform fällt er auf 0.
int HeroArts::bloodlust_strike(int damage) {
    if (!night_form() || sun_shines()) {
        bloodlust_ = 0;
        return damage;
    }
    if (bloodlust_ <= 90.0) bloodlust_ = (bloodlust_ + 10.0) * 1.1;
    if (bloodlust_ >= 150.0) return damage;
    return damage + int(bloodlust_ * damage) / 65;
}

void HeroArts::tick_vampiress(double dt) {
    tick_skulls(dt);
    if (bloodlust_ > 0) {  // 0x537DEC; ob sie kämpft, fragt das Original mit 0x11 ab (hier: Schlag, Kunst, 2 s danach)
        const bool fighting = playing() || c_.hero_.phase != HeroFight::Phase::Idle || c_.time_ < c_.hero_.fight_until;
        bloodlust_ = (std::max)(0.0, bloodlust_ - dt * (fighting ? kLustFallFighting : kLustFall));
    }
    Effect* night = effect_of_night();
    if (!night || c_.hero_dead()) return;
    if (now_ < night->next_strike) return;
    night->next_strike += kBurnEvery;
    burn_in_the_sun();
}

}  // namespace sacred::game
