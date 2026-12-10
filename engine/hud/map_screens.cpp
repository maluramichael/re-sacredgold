#include "hud/map_screens.h"

#include "game/hero_character.h"
#include "game/session.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/overview_map.h"
#include "interact/interaction.h"
#include "ui/ui.h"

namespace sacred::hud {

MapFrame MapScreens::before_hud(Ui& ui, HudInput& in, const MapInput& map, Hud& hud, game::GameSession& s,
                                bool blocked) {
    const game::Hero& h = s.game().hero();
    const MapFrame out = world_.before_hud(ui.scale(), in, map, s.explored(), h.x, h.y, blocked);
    // Das Öffnen schließt Inventar und Statistik (0x6C7BB0); der Gegenstand am Zeiger geht zurück.
    if (out.opened) hud.set_inventory_open(false, s.has_character() ? &s.character() : nullptr);
    hud.set_map_open(world_.is_open());
    overview_ = map.overview_held && !blocked && !world_.is_open();
    return out;
}

void MapScreens::open_stones(Ui& ui, Hud& hud, game::GameSession& s, interact::Interaction& in) {
    std::vector<MapStone> stones;
    for (const interact::Portal* p : interact::portal_list(false))
        stones.push_back(MapStone{p->id, p->cx, p->cy, in.teleporters().count(p->id) != 0, in.display_text(p->label)});
    const game::Hero& h = s.game().hero();
    world_.open_travel(ui.scale(), h.x, h.y, std::move(stones), in.display_text("UI_PORTAL_TITLE"));
    hud.set_inventory_open(false, s.has_character() ? &s.character() : nullptr);
    overview_ = false;
}

void MapScreens::draw_overview(Ui& ui, game::GameSession& s, const interact::Interaction* in, double day_minutes,
                               int map_alpha, bool fog_opaque) {
    if (!overview_ || !images_ || !ui.renderer()) return;
    textures_.begin_frame();
    draw_overview_map(ui, *images_, textures_, collect_map_scene(s, in, day_minutes), map_alpha, fog_opaque);
}

void MapScreens::draw_minimap(Ui& ui, game::GameSession& s, const interact::Interaction* in, double day_minutes,
                              bool fog_opaque) {
    if (overview_ || world_.is_open() || !images_ || !ui.renderer()) return;
    textures_.begin_frame();
    MapScene scene = collect_map_scene(s, in, day_minutes);
    for (MapQuest& q : scene.quests) q.title.clear();  // in der kleinen Karte nur die Zeichen
    hud::draw_minimap(ui, *images_, textures_, scene, fog_opaque);
}

void MapScreens::draw_world(Ui& ui, game::GameSession& s, const interact::Interaction* in, double day_minutes) {
    if (!world_.is_open() || !images_ || !ui.renderer()) return;
    textures_.begin_frame();
    world_.draw(ui, *images_, textures_, collect_map_scene(s, in, day_minutes, world_.lens() > 0), s.data());
}

void MapScreens::set_compass(Hud& hud, const game::GameSession& s, const interact::Interaction* in) const {
    const MapScene scene = collect_map_scene(s, in, 0, false);
    const auto toward = [&](const MapScene::Marker& m, double& dx, double& dy) {
        dx = m.shown ? m.x - scene.hero_x : 0;
        dy = m.shown ? m.y - scene.hero_y : 0;
    };
    double ix = 0, iy = 0, ox = 0, oy = 0;
    toward(scene.markers[1], ix, iy);
    toward(scene.markers[2], ox, oy);
    hud.set_compass_pins(ix, iy, ox, oy);
}

}  // namespace sacred::hud
