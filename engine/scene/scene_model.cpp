#include "scene/scene_model.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace sacred::scene {

SceneModel::SceneModel(GrnFile model, float scale) : model_(std::move(model)), scale_(scale) {
    if (scale_ != 1.0f)
        for (GrnMesh& m : model_.meshes)
            for (Vec3& p : m.positions) p = p * scale_;
    const std::vector<Mat34> bind = bind_pose_world(model_.skeleton, scale_);
    inverse_bind_.resize(bind.size());
    for (size_t b = 0; b < bind.size(); ++b) inverse_bind_[b] = inverse(bind[b]);
    world_ = bind;
    positions_.resize(model_.meshes.size());
    matrices_.resize(model_.meshes.size());
    texture_index_.assign(model_.passes.size(), -2);
    pose(0);
}

void SceneModel::set_motion(std::shared_ptr<const GrnFile> motion) {
    if (motion == motion_) return;  // gleiche Bewegung: Bindung bleibt (Modell für viele Kreaturen geteilt)
    motion_ = std::move(motion);
    binding_ = motion_ ? bind_animation(model_.skeleton, *motion_) : AnimationBinding{};
}

void SceneModel::pose(float time) {
    const float dur = duration();
    float t = 0;
    if (dur > 0) {
        t = std::fmod(time, dur);
        if (t < 0) t += dur;
    }
    pose_world(model_.skeleton, motion_ ? &motion_->animation : nullptr, motion_ ? &binding_ : nullptr, t, scale_,
               world_);
    std::vector<Mat34> skin;
    for (size_t m = 0; m < model_.meshes.size(); ++m) {
        const GrnMesh& mesh = model_.meshes[m];
        skin.resize(mesh.bones.size());
        for (size_t k = 0; k < mesh.bones.size(); ++k) {
            const uint32_t b = mesh.bones[k].bone;
            skin[k] = b < world_.size() ? world_[b] * inverse_bind_[b] : Mat34{};
        }
        positions_[m].resize(mesh.positions.size());
        matrices_[m].resize(mesh.positions.size());
        for (uint32_t p = 0; p < mesh.positions.size(); ++p) {
            matrices_[m][p] = blend_matrix(mesh, p, skin);
            positions_[m][p] = matrices_[m][p].transform_point(mesh.positions[p]);
        }
    }
}

void SceneModel::draw(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                      double dir_a, double dir_b, TextureLookup& lookup, TexturePages& pages) {
    const float s = float(game::kModelPixels * v.zoom);
    const float ox = float(v.screen_x(foot_wx)), oy = float(v.screen_y(foot_wy));
    const float a = float(dir_a), b = float(dir_b), h = float(height_units);
    const float vs = float(game::kViewSin), vc = float(game::kViewCos);
    // Zum Licht hin im Kameraraum (x rechts, y oben, z zum Betrachter), wie engine/model/render.cpp.
    const Vec3 to_light = normalize(Vec3{-1.0f, 3.0f, 1.0f});
    // Ausrichtung ohne Spiegelung (die Modelle sind rechtshändig: x vorn, z oben): lokales x zeigt in die
    // Laufrichtung (a, b) (rechts, zum Betrachter), lokales y = oben x vorn = (b, -a).
    auto rotate = [&](Vec3 p) { return Vec3{a * p.x + b * p.y, b * p.x - a * p.y, p.z}; };
    last_x0 = last_y0 = FLT_MAX;
    last_x1 = last_y1 = -FLT_MAX;
    last_triangles = 0;
    // Tiefe des Fußpunkts zum Betrachter (Bodenebene, relativ zur Bildmitte), nur mit world_depth.
    const float foot_toward =
        world_depth ? float(vc * (foot_wy - v.cam_y) / (game::kModelPixels * game::kViewSin)) : 0.0f;
    const float depth_scale = world_depth ? 8000.0f : 4000.0f;
    r.set_filter(TextureFilter::Linear);
    r.set_alpha_test(true, 0x40);
    for (size_t pi = 0; pi < model_.passes.size(); ++pi) {
        const GrnPass& pass = model_.passes[pi];
        const GrnMaterial* mat = pass.material >= 0 ? &model_.materials[size_t(pass.material)] : nullptr;
        if (!mat || mat->texture < 0) continue;  // reine Farbdurchgänge sind Hilfsgeometrie (docs/module-model.md)
        int& ti = texture_index_[pi];
        if (ti == -2) {
            size_t archive = 0;
            uint32_t index = 0;
            ti = (lookup.locate(model_.textures[size_t(mat->texture)].name, &archive, &index) && archive == 0)
                     ? int(index)
                     : -1;
        }
        const int use = ti >= 0 ? ti : texture_override;
        const TexRef* tr = use >= 0 ? pages.get(uint32_t(use), false) : nullptr;
        const GrnMesh& mesh = model_.meshes[pass.mesh];
        const std::vector<Vec3>& pos = positions_[pass.mesh];
        const std::vector<Mat34>& mats = matrices_[pass.mesh];
        const std::vector<Vec3>* uvs = nullptr;
        if (!pass.uv.constant && pass.uv.set < mesh.tex_coord_sets.size()) uvs = &mesh.tex_coord_sets[pass.uv.set];
        verts_.clear();
        for (const GrnPassTriangle& pt : pass.triangles) {
            const GrnTriangle& tri = mesh.triangles[pt.triangle];
            Vec3 wp[3];
            for (int c = 0; c < 3; ++c) wp[c] = rotate(pos[tri.position[c]]);
            const Vec3 face = normalize(cross(wp[1] - wp[0], wp[2] - wp[0]));
            for (int c = 0; c < 3; ++c) {
                const Vec3 p = wp[c];
                const float pz = p.z + h;
                const float up = -vs * p.y + vc * pz, toward = vc * p.y + vs * pz;
                Vertex vx;
                vx.x = ox + s * p.x;
                vx.y = oy - s * up;
                vx.z = (std::min)(1.0f, (std::max)(0.0f, 0.5f - (toward + foot_toward) / depth_scale));
                float u = 0, vv = 0;
                if (uvs && pt.uv_index[c] < uvs->size()) {
                    u = (*uvs)[pt.uv_index[c]].x;
                    vv = (*uvs)[pt.uv_index[c]].y;
                }
                vx.u = tr ? tr->map_u(u) : 0;
                vx.v = tr ? tr->map_v(vv) : 0;
                Vec3 n = tri.normal[c] < mesh.normals.size()
                             ? normalize(rotate(mats[tri.position[c]].transform_vector(mesh.normals[tri.normal[c]])))
                             : Vec3{};
                if (length(n) < 0.5f) n = face;
                const Vec3 nc{n.x, -vs * n.y + vc * n.z, vc * n.y + vs * n.z};
                const float light = (std::min)(1.0f, 0.56f + (std::max)(0.0f, dot(nc, to_light)));
                const uint32_t l = uint32_t(light * 255.0f + 0.5f);
                vx.color = 0xFF000000u | l << 16 | l << 8 | l;
                verts_.push_back(vx);
                last_x0 = (std::min)(last_x0, vx.x);
                last_x1 = (std::max)(last_x1, vx.x);
                last_y0 = (std::min)(last_y0, vx.y);
                last_y1 = (std::max)(last_y1, vx.y);
            }
            ++last_triangles;
        }
        if (!verts_.empty())
            r.draw_triangles(tr ? tr->id : 0, verts_.data(), int(verts_.size()), BlendMode::Alpha,
                             DepthMode::TestWrite);
    }
    r.set_alpha_test(false, 0x40);
}

}  // namespace sacred::scene
