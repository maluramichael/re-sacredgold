// The view beside the open inventory (engine/game/camera.h, docs/module-hud.md "The view beside the inventory").
#include <cmath>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/camera.h"
#include "game/game.h"
#include "game/path.h"
#include "game/start.h"
#include "game/terrain.h"
#include "hud/hud.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string place(double x, double y) {
    return std::to_string(x) + ", " + std::to_string(y);
}

struct Standing {
    double x = 173688, y = 134781, height = 0;  // the Seraphim's start
};

// The camera beside a hero who stands still, after the view has come to rest.
void settle(game::OriginalCamera& cam, const Standing& hero, game::ViewOffset offset) {
    for (int i = 0; i < 30; ++i) cam.follow(hero.x, hero.y, hero.height, offset);
}

game::HeroConfig seraphim(const Vfs& vfs) {
    const game::HeroSetup setup = game::load_hero_setup(vfs, 1);
    game::HeroConfig cfg;
    cfg.run_speed = setup.run_speed;
    cfg.walk_speed = setup.walk_speed;
    cfg.clip_rate = setup.clip_rate;
    cfg.stand_rate = setup.game_speed;
    cfg.exe_path_search = true;
    return cfg;
}

// The view of the original's screen beside the open windows.
game::View view_beside_windows(game::Game& g) {
    game::OriginalCamera cam;
    settle(cam, {g.hero().x, g.hero().y, g.hero_height()}, {100, 40});
    game::View v;
    v.width = 1024;
    v.height = 768;
    v.cam_x = cam.x;
    v.cam_y = cam.y;
    return v;
}

}  // namespace

SACRED_TEST(camera_offset_of_the_windows) {
    game::WindowViewOffset w;
    check(w.offset().x == 0 && w.offset().y == 0, "no offset before the window was ever open");
    w.update(false);
    check(w.offset().x == 0 && w.offset().y == 0, "a closed window that stays closed gives none");
    w.update(true);
    w.update(true);
    check(w.offset().x == 100 && w.offset().y == 40, "open: (100, 40)");
    w.update(false);
    w.update(false);
    check(w.offset().x == 0 && w.offset().y == -30, "closed again: (0, -30)");
    w.reset();
    check(!w.open() && w.offset().y == 0, "a loaded game starts without an offset");

    hud::Hud hud;
    hud.set_character_open(true);
    w.update(hud.inventory_open());
    check(w.offset().x == 0 && w.offset().y == 0, "the statistics window alone does not move the view");
    hud.set_inventory_open(true);
    w.update(hud.inventory_open());
    check(hud.character_open() && w.offset().x == 100 && w.offset().y == 40, "inventory and statistics: (100, 40)");
}

SACRED_TEST(camera_rests_at_twice_the_offset) {
    const Standing hero;
    game::OriginalCamera cam;
    cam.follow(hero.x, hero.y, hero.height);
    const int x0 = cam.x, y0 = cam.y;
    cam.follow(hero.x, hero.y, hero.height, {100, 40});
    check(cam.x - x0 == 100 && cam.y - y0 == 40, "the first frame moves by the offset");
    settle(cam, hero, {100, 40});
    check(cam.x - x0 == 200 && cam.y - y0 == 80, "open: " + place(cam.x - x0, cam.y - y0) + " (original 200, 80)");
    settle(cam, hero, {0, -30});
    check(std::abs(cam.x - x0) <= 1 && std::abs(cam.y - y0 + 60) <= 1,
          "closed: " + place(cam.x - x0, cam.y - y0) + " (original 0, -60, a pixel left from the halving)");
    const game::ViewOffset rest = game::resting_offset({100, 40});
    check(rest.x == 200 && rest.y == 80, "resting_offset says the same");
}

SACRED_TEST(camera_glide_does_not_depend_on_the_frame_rate) {
    game::ViewGlide slow, fast;
    for (int i = 0; i < 3; ++i) slow.update(1.0 / 30.0, 200, 166);
    for (int i = 0; i < 12; ++i) fast.update(1.0 / 120.0, 200, 166);
    check(std::fabs(slow.x - fast.x) < 1e-6 && std::fabs(slow.y - fast.y) < 1e-6,
          "a tenth of a second: " + place(slow.x, slow.y) + " and " + place(fast.x, fast.y));
    for (int i = 0; i < 60; ++i) fast.update(1.0 / 60.0, 0, 0);
    check(std::fabs(fast.x) < 0.01 && std::fabs(fast.y) < 0.01, "back at the hero when the window closes");
}

// A click beside the open windows means the cell that is drawn there, and the hero walks to it.
SACRED_TEST_DATA(camera_click_with_the_inventory_open) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain terrain(store);
    game::Game g(terrain, seraphim(vfs));
    const game::CellPos start{3237, 2527, 0};  // the open place before the chapel
    g.place_hero(start);
    const game::View v = view_beside_windows(g);
    game::CellPos under;
    check(game::screen_to_cell(terrain, v, 312, 304, 0, under) && under == start,
          "the hero stands at 312, 304: cell " + place(under.x, under.y));

    const game::CellPos goal{3235, 2530, 0};
    const double ux = game::cell_center_units(goal.x), uy = game::cell_center_units(goal.y);
    const double height = terrain.stand_height(ux, uy, 0) * game::kModelPixels * game::kViewCos;
    const double sx = v.screen_x(game::units_to_px_x(ux, uy));
    const double sy = v.screen_y(game::units_to_px_y(ux, uy) - height);
    check(sx < 640 && sy < 380, "the goal is drawn beside the windows: " + place(sx, sy));
    game::CellPos hit;
    check(game::screen_to_cell(terrain, v, sx, sy, 0, hit) && hit == goal, "the click finds " + place(hit.x, hit.y));
    double px = 0, py = 0;
    game::click_point(v, sx, sy, hit, px, py);
    check(g.walk_to(px, py, hit.floor), "there is a way");
    for (int i = 0; i < 600; ++i) g.update(1.0 / 60.0);
    check(g.hero().cell_x() == goal.x && g.hero().cell_y() == goal.y,
          "the hero stands in the clicked cell: " + place(g.hero().cell_x(), g.hero().cell_y()));
}
