#include "scene/scene_outfit.h"

#include <map>

namespace sacred::scene {

OutfitSlots worn_slots(const game::HeroInventory& inventory) {
    static_assert(rules::kEquipSlots == kOutfitSlots, "Plätze der Regeln und des Zubehörs");
    return inventory.worn_types();
}

std::vector<ScenePiece> load_pieces(ActorModels& models, const std::vector<OutfitPiece>& pieces, double now) {
    std::vector<ScenePiece> out;
    for (const OutfitPiece& p : pieces) {
        if (!models.preload(p.model, now)) continue;
        ScenePiece s;
        s.am = models.get(p.model, now);
        s.mount = p.mount;
        s.texture = p.texture ? int(p.texture) : -1;
        s.effect = p.effect;
        if (s.am && s.am->model) out.push_back(std::move(s));
    }
    return out;
}

void draw_pieces(Renderer& r, const SceneModel& host, const std::vector<ScenePiece>& pieces, const game::View& v,
                 double foot_wx, double foot_wy, double height_units, double dir_a, double dir_b, TextureLookup& lookup,
                 TexturePages& pages, bool shadows) {
    for (const ScenePiece& p : pieces) {
        SceneModel& m = *p.am->model;
        const std::vector<Mat34> world = mounted_world(p.mount, m.model().skeleton, m.bind_world(),
                                                       host.model().skeleton, host.world());
        if (world.empty()) continue;
        m.pose_from_world(world);
        p.am->static_posed = false;  // das Modell wird geteilt (z. B. dieselbe Waffe am Boden)
        m.texture_fallback = -1;
        m.texture_override = p.texture;
        m.ambient_share = host.ambient_share;  // dasselbe Licht wie der Träger, im selben Zug gezeichnet
        if (shadows) m.draw_shadow(r, v, foot_wx, foot_wy, height_units, dir_a, dir_b);
        m.draw(r, v, foot_wx, foot_wy, height_units, dir_a, dir_b, lookup, pages);
        m.effect_layer = 0;  // das Modell wird geteilt
    }
}

}  // namespace sacred::scene
