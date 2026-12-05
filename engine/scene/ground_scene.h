#pragma once
// Gegenstände am Boden (game/ground_items.h) als bewegliche Objekte der Welt (docs/module-combat.md "Beute am
// Boden"): je Gegenstand das Granny-Modell seines Typs (Items.pak +0x37, Textur +0x08 als Rückfall wie bei den
// Kreaturen), Goldhaufen in Maßstab 0,33, im Flug nach dem Fallen gehoben (items.md "On the ground": senkrecht
// 190 Einheiten/s, Schwerkraft -290,81, nach etwa 1,31 s am Boden), danach aufrecht mit zufälliger Drehung um die
// Hochachse (das Original lässt sie liegen, wie der Drall sie gedreht hat; nicht nachgebaut, vermutet).
// Gegenstände ohne Modell in models.pak zählen in missing_models; die Sitzung zeichnet für sie eine Marke.
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/session.h"
#include "model/mdl.h"
#include "scene/scene_model.h"
#include "scene/world_scene.h"

namespace sacred {
class TextureLookup;
}

namespace sacred::scene {

struct GroundSceneStats {
    int drawn = 0;
    int missing_models = 0;
    int culled = 0;
};

class GroundScene {
public:
    GroundScene(game::GameSession& session, const ModelPak& models, TextureLookup& lookup, TexturePages& pages);

    void collect(const game::View& v, double now, std::vector<SceneObject>& out);
    const GroundSceneStats& stats() const { return stats_; }
    // Höhe eines fallenden Gegenstands über dem Boden (Modelleinheiten) zur Zeit seit dem Fallen.
    static double flight_height(double since);
    // Hat der Typ ein Modell in models.pak? (für Tests)
    bool has_model(uint32_t type);

private:
    struct Entry {
        std::unique_ptr<SceneModel> model;
        bool failed = false;
        bool posed = false;
    };
    Entry* get(uint32_t type, bool gold);

    game::GameSession& s_;
    const ModelPak& pak_;
    TextureLookup& lookup_;
    TexturePages& pages_;
    std::unordered_map<std::string, Entry> cache_;
    GroundSceneStats stats_;
};

}  // namespace sacred::scene
