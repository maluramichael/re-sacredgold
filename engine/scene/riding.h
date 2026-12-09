#pragma once
// Der Reiter auf seinem Pferd (docs/module-horses.md "Darstellung"): das Pferd wird als Körper gezeichnet, der Reiter
// danach mit seiner Bewegung auf dem Knochen "horse_bone" des Pferdes (das Original hängt den Knochen "Bip01" des
// Reiters an ihn, 0x555300 mit Platz 18). Der Reiter spielt 169 (Sitzen), sonst 166, im Angriff 193 bis 196 und 234
// (docs/re/horses.md "Mounting", "Fighting from horseback").
#include <memory>
#include <vector>

#include "game/combat.h"
#include "scene/actor_models.h"
#include "scene/scene_outfit.h"

namespace sacred::scene {

constexpr int kRideSitSlot = 169, kRideSlot = 166, kRideOneHandedSlot = 194, kRideOneHandedAltSlot = 193,
              kRideBowSlot = 195, kRideBowAltSlot = 196, kRideCrossbowSlot = 234;

// Was zum Zeichnen des Reiters gehört.
struct RiderPose {
    ActorModel* am = nullptr;               // Modell des Helden
    std::shared_ptr<const GrnFile> motion;  // Sitzen oder Angriff
    float t = 0;                            // Zeit darin
    int texture = -1;                       // Items.pak +0x08 der Klasse
    std::vector<ScenePiece> pieces;         // Rüstung und Waffen, am Reiter gehalten
};

// Platz der Bewegung des Reiters: im Angriff die Plätze des Sattels (Armbrust 234, Bogen 195, sonst 194, fehlt er 193),
// sonst 169, fehlt er 166. 0 heißt: das Modell hat keinen.
int rider_slot(ActorModels& models, ActorModel& am, const game::FightPose& pose);

// Zeichnet den Reiter auf dem Knochen des Pferdes `horse`, dessen Pose schon steht (nach SceneModel::pose).
void draw_rider(Renderer& r, const SceneModel& horse, const RiderPose& rider, const game::View& v, double foot_wx,
                double foot_wy, double height_units, double dir_a, double dir_b, TextureLookup& lookup,
                TexturePages& pages, double seconds);

}  // namespace sacred::scene
