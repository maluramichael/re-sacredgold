#include "scene/ground_scene.h"

#include <cmath>

#include "game/coords.h"
#include "gamedata/gamedata.h"
#include "model/grn.h"

namespace sacred::scene {
namespace {

constexpr double kLaunch = 190.0;   // senkrechte Geschwindigkeit beim Fallen (items.md "On the ground")
constexpr double kGravity = 290.81;
constexpr float kGoldScale = 0.33f;

}  // namespace

GroundScene::GroundScene(game::GameSession& session, const ModelPak& models, TextureLookup& lookup,
                         TexturePages& pages)
    : s_(session), pak_(models), lookup_(lookup), pages_(pages) {}

double GroundScene::flight_height(double since) {
    if (since <= 0) return 0;
    const double h = kLaunch * since - 0.5 * kGravity * since * since;
    return h > 0 ? h : 0;
}

GroundScene::Entry* GroundScene::get(uint32_t type, bool gold) {
    const ItemTable& items = s_.data().items;
    if (type == 0 || type >= items.size() || !items[type].used) return nullptr;
    const std::string name = items[type].name();
    const std::string key = name + (gold ? "#gold" : "");
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second.failed ? nullptr : &it->second;
    Entry& e = cache_[key];
    const int mi = name.empty() ? -1 : pak_.find(name);
    if (mi < 0) {
        e.failed = true;
        return nullptr;
    }
    try {
        const MdlEntry& me = pak_.entry(uint32_t(mi));
        const std::vector<uint8_t> grn = pak_.read_grn(uint32_t(mi));
        GrnFile g = parse_grn(ByteView(grn.data(), grn.size()));
        e.model = std::make_unique<SceneModel>(std::move(g), me.scale[0] * (gold ? kGoldScale : 1.0f));
        e.model->world_depth = true;
        e.model->texture_override = items[type].texture() ? int(items[type].texture()) : -1;
    } catch (const std::exception&) {
        e.failed = true;
        e.model.reset();
        return nullptr;
    }
    return &e;
}

bool GroundScene::has_model(uint32_t type) {
    const ItemTable& items = s_.data().items;
    if (type == 0 || type >= items.size() || !items[type].used) return false;
    const std::string name = items[type].name();
    return !name.empty() && pak_.find(name) >= 0;
}

void GroundScene::collect(const game::View& v, double now, std::vector<SceneObject>& out) {
    (void)now;
    stats_ = GroundSceneStats();
    const double margin = 200.0 * v.zoom;
    const int hero_floor = s_.game().hero().floor;
    const double t_now = s_.has_combat() ? s_.combat().time() : 0.0;
    for (const game::GroundItem& gi : s_.ground_items().items()) {
        if (gi.taken || gi.floor != hero_floor) continue;
        const double fx = game::units_to_px_x(gi.x, gi.y), fy = game::units_to_px_y(gi.x, gi.y);
        const double sx = v.screen_x(fx), sy = v.screen_y(fy);
        if (sx < -margin || sy < -margin || sx > v.width + margin || sy > v.height + margin * 2 ||
            !s_.store().loaded(game::unit_to_cell(gi.x) >> 6, game::unit_to_cell(gi.y) >> 6)) {
            ++stats_.culled;
            continue;
        }
        Entry* e = get(gi.type, gi.kind == game::GroundItem::Kind::Gold);
        if (!e) {
            ++stats_.missing_models;
            continue;
        }
        const double height = s_.terrain().stand_height(gi.x, gi.y, gi.floor) + flight_height(t_now - gi.dropped_at);
        double gx = 1, gy = 1, a = 1, b = 0;
        game::heading_to_grid(gi.heading, gx, gy);
        game::grid_dir_to_model(gx, gy, a, b);
        SceneObject o;
        o.cx = game::unit_to_cell(gi.x);
        o.cy = game::unit_to_cell(gi.y);
        TextureLookup* lookup = &lookup_;
        TexturePages* pages = &pages_;
        o.draw = [e, v, fx, fy, height, a, b, lookup, pages](Renderer& r) {
            if (!e->posed) {
                e->model->set_motion(nullptr);
                e->model->pose(0);
                e->posed = true;
            }
            e->model->draw(r, v, fx, fy, height, a, b, *lookup, *pages);
        };
        out.push_back(std::move(o));
        ++stats_.drawn;
    }
}

}  // namespace sacred::scene
