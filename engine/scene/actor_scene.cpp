#include "scene/actor_scene.h"

#include <cmath>
#include <set>
#include <string>

#include "game/coords.h"
#include "model/render.h"

namespace sacred::scene {
namespace {

bool on_screen(const game::View& v, double wx, double wy, double margin) {
    const double sx = v.screen_x(wx), sy = v.screen_y(wy);
    return sx > -margin && sy > -margin && sx < v.width + margin && sy < v.height + margin * 2;
}

}  // namespace

ActorScene::ActorScene(game::GameSession& session, ActorModels& models, TextureLookup& lookup, TexturePages& pages)
    : s_(session), models_(models), lookup_(lookup), pages_(pages) {}

int ActorScene::preload_around(int cx, int cy, int radius, double now) {
    std::set<std::string> names;
    names.insert(s_.hero_setup().model);
    for (const game::Creature& c : s_.population().creatures())
        if (!c.gone && std::abs(c.cell_x() - cx) <= radius && std::abs(c.cell_y() - cy) <= radius)
            names.insert(s_.types().get(c.type).model);
    for (const game::WorldObject& o : s_.population().objects())
        if (!o.gone && std::abs(o.cx - cx) <= radius && std::abs(o.cy - cy) <= radius &&
            s_.types().get(o.type).category != 12)
            names.insert(s_.types().get(o.type).model);
    int n = 0;
    for (const std::string& name : names) n += models_.preload(name, now) ? 1 : 0;
    return n;
}

void ActorScene::collect(const game::View& v, double now, std::vector<SceneObject>& out) {
    stats_ = ActorSceneStats();
    game::SectorStore& store = s_.store();
    game::Terrain& terrain = s_.terrain();
    const double margin = 400.0 * v.zoom;
    TextureLookup* lookup = &lookup_;
    TexturePages* pages = &pages_;

    // Held: Modell der Klasse, Stehen und Laufen (Plätze 1 und 40 der Reihen, wie -preview game).
    {
        const game::Hero& h = s_.game().hero();
        ActorModel* am = models_.get(s_.hero_setup().model, now);
        if (am && am->model) {
            const double fx = game::units_to_px_x(h.x, h.y), fy = game::units_to_px_y(h.x, h.y);
            const double height = s_.game().hero_height();
            double a = 1, b = 0;
            game::grid_dir_to_model(h.dir_x, h.dir_y, a, b);
            std::shared_ptr<const GrnFile> m = h.gait == game::Gait::Run ? am->run : am->stand;
            const float t = float(h.clip_time);
            SceneObject o;
            o.cx = h.cell_x();
            o.cy = h.cell_y();
            o.draw = [am, m, t, v, fx, fy, height, a, b, lookup, pages](Renderer& r) {
                am->model->set_motion(m);
                am->model->pose(t);
                am->static_posed = false;
                am->model->draw(r, v, fx, fy, height, a, b, *lookup, *pages);
            };
            out.push_back(std::move(o));
        }
    }

    if (draw_creatures) {
        for (const game::Creature& c : s_.population().creatures()) {
            if (c.gone) continue;
            const double fx = game::units_to_px_x(c.x, c.y), fy = game::units_to_px_y(c.x, c.y);
            if (!on_screen(v, fx, fy, margin) || !store.loaded(c.sector_x(), c.sector_y())) {
                ++stats_.culled;
                continue;
            }
            ActorModel* am = models_.get(s_.types().get(c.type).model, now);
            if (!am || !am->model) {
                ++stats_.missing_models;
                continue;
            }
            std::shared_ptr<const GrnFile> m = c.stride == game::Stride::Run    ? (am->run ? am->run : am->walk)
                                               : c.stride == game::Stride::Walk ? (am->walk ? am->walk : am->run)
                                                                                : am->stand;
            if (!m) m = am->stand;
            const double height = terrain.stand_height(c.x, c.y, c.floor);
            double a = 1, b = 0;
            game::grid_dir_to_model(c.dir_x, c.dir_y, a, b);
            const float t = float(c.clip_time + (c.stride == game::Stride::Stand ? c.clip_phase : 0.0));
            SceneObject o;
            o.cx = c.cell_x();
            o.cy = c.cell_y();
            o.draw = [am, m, t, v, fx, fy, height, a, b, lookup, pages](Renderer& r) {
                am->model->set_motion(m);
                am->model->pose(t);
                am->static_posed = false;
                am->model->draw(r, v, fx, fy, height, a, b, *lookup, *pages);
            };
            out.push_back(std::move(o));
            ++stats_.creatures;
        }
    }

    if (draw_objects) {
        for (const game::WorldObject& ob : s_.population().objects()) {
            if (ob.gone) continue;
            const double ux = ob.has_point ? ob.px : ob.x, uy = ob.has_point ? ob.py : ob.y;
            const double fx = game::units_to_px_x(ux, uy), fy = game::units_to_px_y(ux, uy);
            if (!on_screen(v, fx, fy, margin) || !store.loaded(ob.sector_x(), ob.sector_y())) {
                ++stats_.culled;
                continue;
            }
            const game::ActorType& t = s_.types().get(ob.type);
            if (t.category == 12) continue;  // Effekte: Partikel, kein Modell
            ActorModel* am = models_.get(t.model, now);
            if (!am || !am->model) {
                ++stats_.missing_models;
                continue;
            }
            // Standhöhe der Zelle auf ihrer Ebene (docs/02 §7.3: "at the object's height on its level").
            const double height = terrain.stand_height(ob.x, ob.y, ob.floor);
            double gx = 1, gy = 1, a = 1, b = 0;
            game::heading_to_grid(ob.heading, gx, gy);
            game::grid_dir_to_model(gx, gy, a, b);
            SceneObject o;
            o.cx = ob.cx;
            o.cy = ob.cy;
            o.draw = [am, v, fx, fy, height, a, b, lookup, pages](Renderer& r) {
                if (!am->static_posed) {
                    am->model->set_motion(nullptr);
                    am->model->pose(0);
                    am->static_posed = true;
                }
                am->model->draw(r, v, fx, fy, height, a, b, *lookup, *pages);
            };
            out.push_back(std::move(o));
            ++stats_.objects;
        }
    }
}

}  // namespace sacred::scene
