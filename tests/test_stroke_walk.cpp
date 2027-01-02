// A left click on the ground during a stroke (docs/module-combat.md "The hero attacks"), through the real program:
// the click logic lives in the app. The combat side is combat_walk_cuts_the_stroke (test_combat.cpp).
#include <cstdio>
#include <string>

#include "check.h"
#include "core/file.h"
#include "run_game.h"

using sacred::test::check;

SACRED_TEST_DATA(app_click_on_ground_in_a_stroke) {
    const std::string exe = sacred::test::game_program();
    if (!sacred::file_exists(exe)) {
        check(false, exe + " is missing (tools/build.py, build-mac.sh)");
        return;
    }
    // A goblin beside the new Seraphim, at 612,305 on the 1024x768 picture. First the button stays down on it and the
    // pointer slides onto the ground, then a single click on it and one on the ground in that stroke.
    constexpr const char* kScript =
        "await movie; +700:skip; await game; +1500:key enter; +900:key enter; +900:key enter; +900:key enter; "
        "+1000:spawn 76 3239 2527 1; +2000:press 612 305; +200:move 200 520; +900:release; "
        "+1500:press 612 305; +50:release; +350:click 200 520; +1000:quit";
    bool ended = false;
    const std::string log =
        sacred::test::run_game({exe, "-data", game_dir, "-background", "-original", "-class", "1", "-tp", "3237,2527",
                                "-cheat-god", "-no-logos", "-no-intro", "-script", kScript},
                               ended);
    check(ended, "the run ends by itself");
    const std::string attack = "Angriff auf Kreatur", walk = "-> Zelle";
    const size_t held = log.find(attack);
    const size_t again = held == std::string::npos ? held : log.find(attack, held + attack.size());
    check(again != std::string::npos, "both presses on the goblin attack it");
    if (again == std::string::npos) {
        std::printf("%s\n", log.c_str());
        return;
    }
    check(log.find(walk, held) > again, "held on the foe and slid onto the ground: the attack stays");
    check(log.find(walk, again) != std::string::npos, "a click on the ground in the stroke orders the walk");
}
