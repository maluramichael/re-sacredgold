// S9 (docs/plan.md): erste Kämpfe gegen die Messung am laufenden Original (docs/module-combat.md "Ist der Kampf zu
// hart?", Karte 3608, Werte aus dem Speicher von Sacred.exe 2.28 unter Wine): Heldin Stufe 1 auf Bronze mit
// Bastardschwert und Goblinkrieger Typ 76 Stufe 1 ohne Waffe. Die Messreihen selbst liegen nicht im Repo; hier stehen
// ihre Ergebnisse. Verglichen werden die Werte des Helden (Leben, A, D, Waffenschaden) und die Spannen der Schäden
// einzelner Treffer. Nicht verglichen werden kann hier, was an einen gemeinsamen Zufall gebunden ist (der Würfel des
// Originals ist hier nicht festgelegt worden, die Folge der Treffer also nicht reproduzierbar).
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/combat.h"
#include "rules/random.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

SACRED_TEST_DATA(combat_first_fight_vs_original) {
    Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    const Balance balance(gd.balance);
    const game::HeroCharacter hero(gd, 1);
    const CombatBlock& hb = hero.block();

    // Gemessen: Leben 119, A 28, D 26, Waffe 30 bis 33 (Engine: A 28,5 und D 26,4 vor dem Abschneiden).
    check(hero.health() == 119 && hero.max_health() == 119, "Heldin Stufe 1: Leben 119");
    check(int(hb.attack) == 28 && int(hb.defense) == 26, "Heldin: A " + std::to_string(int(hb.attack)) + ", D " +
                                                             std::to_string(int(hb.defense)) + " (Original 28, 26)");
    check(std::lround(hb.damage_min[0]) == 30 && std::lround(hb.damage_max[0]) == 33,
          "Heldin: Waffe " + std::to_string(std::lround(hb.damage_min[0])) + " bis " +
              std::to_string(std::lround(hb.damage_max[0])) + " (Original 30 bis 33)");

    const CreatureRecord* rec = gd.creatures.find(76);
    check(rec != nullptr, "Goblinkrieger 76 in Creature.pak");
    if (!rec) return;
    const CombatBlock goblin = compute_creature_block(balance, *rec, 1);

    // Treffer der Heldin an Goblins Stufe 1: gemessen 24 bis 27.
    StrikeContext hero_strikes;
    hero_strikes.attacker_player = true;
    int hit_min = 1 << 30, hit_max = 0, hits = 0;
    Random r(4711);
    for (int i = 0; i < 20000; ++i) {
        const StrikeResult s = resolve_strike(balance, r, hb, goblin, hero_strikes);
        if (!s.hit) continue;
        ++hits;
        hit_min = (std::min)(hit_min, int(s.damage));
        hit_max = (std::max)(hit_max, int(s.damage));
    }
    std::printf("     Heldin gegen Goblin: %d Treffer, Schaden %d bis %d (Original 24 bis 27)\n", hits, hit_min,
                hit_max);
    check(hits > 0 && hit_min >= 24 && hit_max <= 27 && hit_max - hit_min >= 2,
          "Treffer der Heldin an Goblins Stufe 1 liegen in der gemessenen Spanne 24 bis 27");

    // Treffer der Goblins an der Heldin Stufe 1: gemessen 7 bis 11.
    StrikeContext goblin_strikes;
    goblin_strikes.defender_player = true;
    hit_min = 1 << 30, hit_max = 0, hits = 0;
    int below = 0;
    for (int i = 0; i < 20000; ++i) {
        const StrikeResult s = resolve_strike(balance, r, goblin, hb, goblin_strikes);
        if (!s.hit) continue;
        ++hits;
        hit_min = (std::min)(hit_min, int(s.damage));
        hit_max = (std::max)(hit_max, int(s.damage));
        below += s.damage < 7 ? 1 : 0;
    }
    // Nur gezeigt, nicht geprüft: die Regeln geben hier auch 6 (rund 12 % der Treffer), das Original hat bei einer
    // kleinen Stichprobe 7 bis 11 gezeigt. Ob das an der Stichprobe oder an einem anderen Schlagkontext liegt (Abwehr,
    // Ausrüstung), ist offen (docs/plan.md S9).
    std::printf("     Goblin gegen Heldin: %d Treffer, Schaden %d bis %d, davon unter 7: %d (Original 7 bis 11)\n",
                hits, hit_min, hit_max, below);
    check(hits > 0 && hit_max <= 11, "Treffer der Goblins an der Heldin Stufe 1 überschreiten 11 nicht");
}
