#include "scene/riding.h"

#include "model/equipment.h"

namespace sacred::scene {

int rider_slot(ActorModels& models, ActorModel& am, const game::FightPose& pose) {
    using A = game::FightPose::Action;
    if (pose.action == A::Attack || pose.action == A::Art) {
        const int wc = pose.weapon_class;
        const int want[3] = {wc == 12 || wc == 14  ? kRideCrossbowSlot
                             : wc == 7 || wc == 13 ? kRideBowSlot
                                                   : kRideOneHandedSlot,
                             wc == 7 || wc == 13 ? kRideBowAltSlot : kRideOneHandedAltSlot, kRideOneHandedAltSlot};
        for (int slot : want)
            if (models.slot_motion(am, slot)) return slot;
    }
    for (int slot : {kRideSitSlot, kRideSlot})
        if (models.slot_motion(am, slot)) return slot;
    return 0;
}

void draw_rider(Renderer& r, const SceneModel& horse, const RiderPose& rider, const game::View& v, double foot_wx,
                double foot_wy, double height_units, double dir_a, double dir_b, TextureLookup& lookup,
                TexturePages& pages, double seconds) {
    if (!rider.am || !rider.am->model) return;
    SceneModel& rm = *rider.am->model;
    const int bone = find_bone(horse.model().skeleton, "horse_bone");
    if (bone < 0 || size_t(bone) >= horse.world().size()) return;
    // Die Pose des Reiters für sich (Wurzel im Modellrahmen), danach auf den Knochen des Pferdes gesetzt.
    rm.set_motion(rider.motion);
    rm.pose(rider.t);
    rider.am->static_posed = false;
    std::vector<Mat34> world = rm.world();
    if (world.empty()) return;
    const Mat34 on_bone = strip_scale(horse.world()[size_t(bone)]);
    const Mat34 attach = on_bone;
    for (Mat34& w : world) w = attach * w;
    rm.pose_from_world(world);
    rm.texture_fallback = rider.texture;
    rm.ambient_share = SceneModel::kShareFigure;
    rm.draw(r, v, foot_wx, foot_wy, height_units, dir_a, dir_b, lookup, pages);
    if (!rider.pieces.empty())
        draw_pieces(r, rm, rider.pieces, v, foot_wx, foot_wy, height_units, dir_a, dir_b, lookup, pages, seconds,
                    false);
}

}  // namespace sacred::scene
