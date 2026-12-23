// Combos (docs/combat/kampfkuenste.md "Combos"): four per hero, up to four arts each, triggered like one art. Read in
// the GOG exe 2.28: the setter 0x5813D0, the order 0x530186, the first step 0x542B5B, the runner 0x4FE870, the use
// 0x562470 and the tick 0x562730.
#include <algorithm>
#include <limits>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {
namespace {

// The next step comes once less than 0.3 of the clip is left.
constexpr double kStepShare = 0.7;
// The runner chooses from the hero's list of hostiles, nearest first, at most 55. assumption: his look, which fills it,
// reaches as far as this (not read).
constexpr double kComboLook = 1000.0;
constexpr size_t kComboList = 55;
constexpr int kAnimalClass = 6;  // Creature.pak
constexpr int kNearLevel = 5;

int launch_of(uint16_t id) {
    if (const rules::SpellRecord* s = rules::known_spell(id)) return s->launch;
    const rules::WeaponArtRecord* a = rules::known_weapon_art(id);
    return a ? a->launch : -1;
}

}  // namespace

bool is_combo_slot(uint16_t id) {
    return id >= kComboId && id < kComboId + std::tuple_size<HeroCombos>::value;
}

bool set_combo(HeroCharacter& hero, int index, const std::array<ComboStep, 4>& steps) {
    if (index < 0 || index >= int(hero.combos().size())) return false;
    HeroCombo& c = hero.mutable_combos()[size_t(index)];
    c = HeroCombo();
    std::vector<float> times;
    for (size_t i = 0; i < steps.size(); ++i) {
        c.arts[i] = steps[i].art;
        c.levels[i] = steps[i].level;
        // The time of the table at the step's level, not shortened by skills or items.
        if (const rules::WeaponArtRecord* a = rules::known_weapon_art(steps[i].art))
            times.push_back(rules::weapon_art_regeneration(*a, steps[i].level));
        else if (const rules::SpellRecord* s = rules::known_spell(steps[i].art))
            times.push_back(rules::spell_regeneration(*s, steps[i].level));
    }
    c.wait = rules::combo_time(times);
    return true;
}

ArtOrder HeroArts::run_combo(const ComboRun& order) {
    if (c_.hero_dead()) return ArtOrder::Refused;
    if (combo_.run || (playing() && !action_.acted)) return ArtOrder::Busy;
    const HeroCombo& c = hero().combos()[size_t(order.run - 1)];
    if (c.done < c.wait) return ArtOrder::Recharging;
    combo_ = order;
    // Without a first art nothing keeps the combo running (0x542C6A).
    if (!c.arts[0]) {
        end_combo();
        return ArtOrder::Refused;
    }
    return next_combo_step();
}

// Gives the next step that can be made. The first goes to the order's creature; each later one takes its creature
// anew by the art's kind of target, and empty and refused steps pass.
ArtOrder HeroArts::next_combo_step() {
    const HeroCombo c = hero().combos()[size_t(combo_.run - 1)];
    while (combo_.run) {
        const int k = combo_.step++;
        const auto art = uint16_t(c.arts[k]);
        const int level = (std::max)(1, int(c.levels[k]));
        double x = combo_.x, y = combo_.y;
        if (art && k > 0 && !retarget_combo(art, x, y)) break;
        if (combo_.step >= 4) combo_.run = 0;  // past the fourth, before the art is used
        if (!art) continue;
        finish();  // the step takes the place of the art in play
        combo_.level = level;
        const ArtOrder o = make(art, combo_.target, x, y, combo_.floor);
        combo_.level = 0;
        if (o == ArtOrder::Started || o == ArtOrder::Walking) return o;
    }
    end_combo();
    return ArtOrder::Refused;
}

// The creature of the next step (0x4FE870). false: a jump, a strike on a foe or the raising finds none, the combo ends.
bool HeroArts::retarget_combo(uint16_t id, double& x, double& y) {
    const bool jump = id == 1003 || id == 1017 || id == 1032;
    const int launch = launch_of(id);
    if (!jump && launch != rules::kLaunchEnemy && launch != rules::kLaunchDead) return true;  // kept, or himself
    if (!jump && launch == rules::kLaunchDead) {
        const Hero& h = s_.game().hero();
        if (!c_.creature(combo_.target) || alive(combo_.target)) combo_.target = corpse_near(h.x, h.y, kComboLook);
        const Creature* body = c_.creature(combo_.target);
        if (!body) return false;
        x = body->x;  // the raising looks for its corpse at the point
        y = body->y;
        return true;
    }
    if (!jump && alive(combo_.target) && c_.attackable(combo_.target)) return true;
    const uint32_t foe = next_combo_foe(jump);
    if (foe) combo_.target = foe;
    return foe != 0;
}

// Another hostile than the step's creature, 0 for none. A jump takes the first with a straight way; a strike scores 5
// each for no animal, nearer than the step's creature and a level within 5, the nearest of a tie.
uint32_t HeroArts::next_combo_foe(bool jump) {
    const Hero& h = s_.game().hero();
    std::vector<uint32_t> foes = foes_within(h.x, h.y, kComboLook, FoeReach::Center);
    if (foes.size() > kComboList) foes.resize(kComboList);
    const Creature* old = c_.creature(combo_.target);
    const double old_far = old ? std::hypot(old->x - h.x, old->y - h.y) : std::numeric_limits<double>::max();
    uint32_t best = 0;
    int best_score = -1;
    for (const uint32_t other : foes) {
        if (other == combo_.target || !alive(other)) continue;
        const Creature* n = c_.creature(other);
        if (jump) {
            if (n->floor == h.floor && straight_line(s_.terrain(), CellPos{h.cell_x(), h.cell_y(), h.floor},
                                                     CellPos{n->cell_x(), n->cell_y(), -1}, nullptr))
                return other;
            continue;
        }
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(n->type));
        const CreatureFight* f = c_.ensure(other);
        n = c_.creature(other);
        int score = rec && rec->creature_class == kAnimalClass ? 0 : 5;
        if (std::hypot(n->x - h.x, n->y - h.y) < old_far) score += 5;
        if (f && std::abs(f->level - c_.hero_level()) <= kNearLevel) score += 5;
        if (score > best_score) {
            best = other;
            best_score = score;
        }
    }
    return best;
}

void HeroArts::end_combo() {
    combo_.run = 0;
    combo_.step = 0;
}

void HeroArts::tick_combos() {
    if (combo_.run) {
        // Sweeps and thrown blades act all through their clip, the others are given their act first.
        const bool through =
            action_.style == ArtStyle::Sweep || action_.style == ArtStyle::Whirl || action_.style == ArtStyle::Blades;
        if (c_.hero_dead() || (!action_.id && action_.approaching))
            end_combo();  // the order ended on the way to its creature
        else if (!action_.id || (playing() && (action_.acted || through) && action_.t > kStepShare * action_.len))
            next_combo_step();
    }
    if (!combo_.run && !action_.id) combo_.mark = 0;
}

// 0x562730: a combo that is not ready regenerates at 1 + the mean of its steps' attributes, not held at its time.
void HeroArts::regenerate_combos(double dt) {
    const rules::CombatBlock& b = hero().block();
    for (HeroCombo& c : hero().mutable_combos()) {
        if (c.done >= c.wait) continue;
        std::vector<int> attributes;
        for (int i = 0; i < 4; ++i)
            if (c.arts[i] && c.levels[i])
                attributes.push_back(b.attributes[c.arts[i] < 1000 ? rules::kMagRegen : rules::kPhysRegen]);
        c.speed = rules::combo_speed(attributes);
        c.done = float(c.done + dt * c.speed);
    }
}

// 0x562470 while a combo runs: the running one starts over, every combo loses the art's time.
void HeroArts::use_combos(double seconds) {
    HeroCombos& combos = hero().mutable_combos();
    for (size_t i = 0; i < combos.size(); ++i) {
        if (combo_.run == int(i) + 1) {
            combo_.mark = combo_.run;
            combos[i].done = 0;
        }
        combos[i].done = float(std::clamp(double(combos[i].done) - seconds, 0.0, double(combos[i].wait)));
    }
}

}  // namespace sacred::game
