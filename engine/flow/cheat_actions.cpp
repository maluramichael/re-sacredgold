#include "flow/cheat_actions.h"

#include <algorithm>
#include <cstdio>

#include "game/arts.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/character.h"
#include "rules/item_rules.h"

namespace sacred::flow {
namespace {

std::string fmt(const char* f, long long a = 0, long long b = 0) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), f, a, b);
    return buf;
}

// Was ein Held tragen kann: dieselbe Auswahl wie beim Aufheben (Interaction::adopt_item); Kreaturen, Behälter, Tore und
// Wegweiser (erstes Wort Bit 22) gehören nicht in den Rucksack.
bool carried_type(const GameData& gd, uint32_t type) {
    if (type == 0 || type >= gd.items.size()) return false;
    const int c = gd.items[type].category();
    const bool carried = (c >= rules::cat::Weapon && c <= 9) || c == rules::cat::Shield || c == 15 ||
                         (c >= rules::cat::Book && c <= rules::cat::Upgrade) || c == rules::cat::Rune;
    return carried && (gd.items[type].flags_word() & 0x400000u) == 0;
}

}  // namespace

double next_cheat_speed(double current) {
    static const double kSteps[] = {1.0, 2.0, 3.0, 5.0, 10.0};
    for (double s : kSteps)
        if (s > current + 1e-9) return s;
    return kSteps[0];
}

void apply_cheat_state(game::GameSession& s, const Cheats& c) {
    if (!s.has_combat()) return;
    s.combat().set_hero_protected(c.god);
    s.combat().set_cheat_kill(c.kill);
    s.combat().set_cheat_unseen(c.unseen);
    if (c.arts && s.has_character()) s.combat().arts().learn_all();
    if (c.speed != s.config().hero_speed) s.set_hero_speed(c.speed);
    if (c.any()) s.mark_cheated();
}

std::string apply_cheat(game::GameSession& s, Cheats& c, const CheatCommand& cmd) {
    if (!s.has_character() || !s.has_combat()) return "No game";
    game::HeroCharacter& hero = s.character();
    std::string out;
    switch (cmd.kind) {
        case CheatKind::God:
            c.god = !c.god;
            s.combat().set_hero_protected(c.god);
            out = c.god ? "Invulnerable on" : "Invulnerable off";
            break;
        case CheatKind::Kill:
            c.kill = !c.kill;
            s.combat().set_cheat_kill(c.kill);
            out = c.kill ? "One hit kills on" : "One hit kills off";
            break;
        case CheatKind::Unseen:
            c.unseen = !c.unseen;
            s.combat().set_cheat_unseen(c.unseen);
            out = c.unseen ? "Enemies ignore the hero" : "Enemies notice the hero again";
            break;
        case CheatKind::Arts:
            c.arts = true;
            s.combat().arts().learn_all();
            out = "All combat arts learned";
            break;
        case CheatKind::Speed:
            c.speed = cmd.value > 0 ? std::min(10.0, double(cmd.value)) : next_cheat_speed(c.speed);
            s.set_hero_speed(c.speed);
            out = fmt("Walk speed %lldx", (long long)c.speed);
            break;
        case CheatKind::Heal:
            if (s.combat().hero_dead()) return "The hero is dead";
            s.combat().script_health(0, 100);
            out = "Health full";
            break;
        case CheatKind::Gold: {
            if (cmd.value <= 0) return "Gold: enter a number";
            hero.inventory().add_gold(uint32_t(std::min<int64_t>(cmd.value, 0xFFFFFFFFll)));
            out = fmt("Gold +%lld, now %lld", cmd.value, (long long)hero.inventory().gold());
            break;
        }
        case CheatKind::Item: {
            const GameData& gd = s.data();
            const uint32_t type = uint32_t(std::max<int64_t>(0, std::min<int64_t>(cmd.value, 0x7FFFFFFFll)));
            if (!carried_type(gd, type)) return fmt("Type %lld is not an item", cmd.value);
            if (hero.give_item(type) == 0) return fmt("Type %lld: backpack is full", cmd.value);
            out = fmt("Item %lld is in the backpack", cmd.value);
            break;
        }
        case CheatKind::Level: {
            const uint32_t need = rules::experience_to_next_level(hero.experience());
            if (need == 0) return "Highest level reached";
            s.combat().add_experience(need);
            out = fmt("Level %lld", hero.level());
            break;
        }
        case CheatKind::AttributePoints:
            hero.add_points(int(std::max<int64_t>(1, std::min<int64_t>(cmd.value, 1000))), 0);
            out = fmt("Attribute points free: %lld", hero.attribute_points());
            break;
        case CheatKind::SkillPoints:
            hero.add_points(0, int(std::max<int64_t>(1, std::min<int64_t>(cmd.value, 1000))));
            out = fmt("Skill points free: %lld", hero.skill_points());
            break;
        case CheatKind::KillInSight: {
            const int n = s.combat().cheat_kill_in_sight();
            if (n == 0) return "No enemy in sight";
            out = fmt("%lld enemies killed", n);
            break;
        }
    }
    s.mark_cheated();
    return out;
}

}  // namespace sacred::flow
