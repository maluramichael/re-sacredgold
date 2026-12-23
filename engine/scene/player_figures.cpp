#include "scene/player_figures.h"

#include "game/coords.h"
#include "model/render.h"
#include "scene/scene_outfit.h"

namespace sacred::scene {
namespace {

// Höhe über dem Fuß, an der Namen und Chat stehen, in Modelleinheiten (die Helden sind rund 100 hoch; eigene
// Festlegung nach dem Bild).
constexpr double kHeadUnits = 92.0;

}  // namespace

void hero_head_point(game::GameSession& s, const game::View& v, double x, double y, int floor, double* sx, double* sy) {
    const double fx = game::units_to_px_x(x, y), fy = game::units_to_px_y(x, y);
    const double h = s.terrain().stand_height(x, y, floor) + kHeadUnits;
    *sx = v.screen_x(fx);
    *sy = v.screen_y(fy - h * game::kModelPixels * game::kViewCos);
}

PlayerFigures::PlayerFigures(game::GameSession& session, ActorModels& models, TextureLookup& lookup,
                             TexturePages& pages)
    : s_(session), models_(models), lookup_(lookup), pages_(pages) {}

bool PlayerFigures::visible(const RemoteFigure& f) {
    const int cx = game::unit_to_cell(f.x), cy = game::unit_to_cell(f.y);
    if (!s_.store().loaded(cx >> 6, cy >> 6)) return false;
    // Wie scene/actor_scene.cpp (OpenSacred docs/re/drawing.md "Buildings: masks and layers"): Ebene 0 immer, ein
    // Stockwerk nur, wenn der Gebäudezustand es zeigt oder das Gebäude offen ist.
    if (f.floor <= 0) return true;
    const game::BuildingRef b = s_.terrain().building(cx, cy);
    if (!b.valid || (b.flags & 0x400u)) return true;
    const uint16_t state = s_.game().building_state(b.index);
    int layer = 0;
    while (layer < 16 && !(state & (1u << layer))) ++layer;
    return layer == f.floor;
}

bool PlayerFigures::head_point(const game::View& v, const RemoteFigure& f, double* sx, double* sy) {
    if (!visible(f)) return false;
    hero_head_point(s_, v, f.x, f.y, f.floor, sx, sy);
    return *sx > -200 && *sy > -200 && *sx < v.width + 200 && *sy < v.height + 200;
}

void PlayerFigures::collect(const game::View& v, double now, const std::vector<RemoteFigure>& figures,
                            std::vector<SceneObject>& out) {
    stats_ = PlayerFigureStats();
    const double margin = 400.0 * v.zoom;
    TextureLookup* lookup = &lookup_;
    TexturePages* pages = &pages_;
    for (const RemoteFigure& f : figures) {
        const double fx = game::units_to_px_x(f.x, f.y), fy = game::units_to_px_y(f.x, f.y);
        const double sx = v.screen_x(fx), sy = v.screen_y(fy);
        if (sx < -margin || sy < -margin || sx > v.width + margin || sy > v.height + margin * 2 || !visible(f)) {
            ++stats_.culled;
            continue;
        }
        models_.preload(f.model, now);  // at once: she must not be missing in the picture of a change of form
        ActorModel* am = models_.get(f.model, now);
        if (!am || !am->model) {
            ++stats_.missing;
            continue;
        }
        std::shared_ptr<const GrnFile> motion = f.art_slot ? models_.slot_motion(*am, f.art_slot) : nullptr;
        const bool art = motion != nullptr;
        if (!art) motion = models_.gait_motion(*am, f.running ? game::Gait::Run : game::Gait::Stand, f.weapon_class);
        if (!motion) motion = am->stand;
        const auto pieces = std::make_shared<const std::vector<ScenePiece>>(load_pieces(models_, f.pieces, now));
        double a = 1, b = 0;
        game::grid_dir_to_model(f.dir_x, f.dir_y, a, b);
        const double height = s_.terrain().stand_height(f.x, f.y, f.floor);
        const float t = float(art ? f.art_part * (motion->animation.duration - 0.005) : f.clip_time);
        const int texture = f.texture;
        const bool upstairs = f.floor > 0;
        SceneObject o;
        o.cx = game::unit_to_cell(f.x);
        o.cy = game::unit_to_cell(f.y);
        o.draw = [am, motion, t, v, fx, fy, height, a, b, texture, upstairs, lookup, pages, pieces, now](Renderer& r) {
            SceneModel& m = *am->model;
            m.set_motion(motion);
            m.pose(t);
            am->static_posed = false;
            m.texture_fallback = texture;
            m.texture_override = -1;  // das Modell wird mit der Welt geteilt
            m.ambient_share = SceneModel::kShareFigure;
            // Schatten wie bei Kreaturen (scene/actor_scene.cpp); die Größe der Punkte ist die Vorgabe 50.
            if (upstairs)
                m.draw_shadow_dots(r, v, fx, fy, height, a, b, 50, *lookup, *pages);
            else
                m.draw_shadow(r, v, fx, fy, height, a, b);
            m.draw(r, v, fx, fy, height, a, b, *lookup, *pages);
            draw_pieces(r, m, *pieces, v, fx, fy, height, a, b, *lookup, *pages, now, !upstairs);
        };
        out.push_back(std::move(o));
        ++stats_.drawn;
    }
}

}  // namespace sacred::scene
