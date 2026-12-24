#include "scene/scene_outfit.h"
#include "gamedata/items.h"
#include "rules/item_rules.h"

#include <map>

namespace sacred::scene {

OutfitSlots worn_slots(const game::HeroInventory& inventory) {
    static_assert(rules::kEquipSlots == kOutfitSlots, "Plätze der Regeln und des Zubehörs");
    return inventory.worn_types();
}

OutfitSlots creature_slots(const ItemTable& items, const WeaponTable& weapons, const std::vector<int32_t>& equipment) {
    OutfitSlots slots = creature_hands(items, weapons, equipment);
    for (const int32_t t : equipment) {
        if (t <= 0 || size_t(t) >= items.size()) continue;
        const int category = items[size_t(t)].category();
        for (int s = 0; s < kOutfitSlots; ++s) {
            if (slots[size_t(s)] || s == rules::kLeftHand || s == rules::kRightHand) continue;
            if (!rules::slot_accepts(s, category, uint32_t(t), 0)) continue;
            slots[size_t(s)] = uint32_t(t);
            break;
        }
    }
    return slots;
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
        s.shimmer = p.shimmer;
        if (s.am && s.am->model) out.push_back(std::move(s));
    }
    return out;
}

void draw_pieces(Renderer& r, const SceneModel& host, const std::vector<ScenePiece>& pieces, const game::View& v,
                 double foot_wx, double foot_wy, double height_units, double dir_a, double dir_b, TextureLookup& lookup,
                 TexturePages& pages, double seconds, bool shadows) {
    const uint16_t ms = effect_clock(seconds);
    std::map<uint32_t, TextureId> layers;  // Teile mit gleichem Effekt teilen die Unterlage
    Image layer;
    for (const ScenePiece& p : pieces) {
        SceneModel& m = *p.am->model;
        const std::vector<Mat34> world =
            mounted_world(p.mount, m.model().skeleton, m.bind_world(), host.model().skeleton, host.world());
        if (world.empty()) continue;
        m.pose_from_world(world);
        p.am->static_posed = false;  // das Modell wird geteilt (z. B. dieselbe Waffe am Boden)
        m.texture_fallback = -1;
        m.texture_override = p.texture;
        if (p.shimmer) {
            m.set_shimmer(shimmer_color(seconds));
        } else if (item_effect_drawn(p.effect.kind)) {
            const uint32_t key = p.effect.texture * 16 + uint32_t(p.effect.kind);
            auto it = layers.find(key);
            if (it == layers.end() && effect_layer(lookup, p.effect, ms, layer))
                it = layers.emplace(key, pages.animated(key, layer)).first;
            if (it != layers.end()) m.effect_layer = it->second;
        }
        m.ambient_share = host.ambient_share;  // dasselbe Licht wie der Träger, im selben Zug gezeichnet
        m.glow_layer = host.glow_layer;
        m.glow_color = host.glow_color;
        if (shadows) m.draw_shadow(r, v, foot_wx, foot_wy, height_units, dir_a, dir_b);
        m.draw(r, v, foot_wx, foot_wy, height_units, dir_a, dir_b, lookup, pages);
        m.effect_layer = 0;  // das Modell wird geteilt
        m.glow_layer = 0;
        m.set_shimmer(0);
    }
}

}  // namespace sacred::scene
