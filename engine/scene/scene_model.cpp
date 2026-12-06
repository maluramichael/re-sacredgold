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
    bind_world_ = world_ = bind;
    for (size_t b = 0; b < model_.skeleton.size() && b < world_.size(); ++b)
        if (model_.skeleton[b].name == "Bip01 Head") head_bone_ = int(b);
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
    skin_meshes(model_, inverse_bind_, world_, skinned_);
}

void SceneModel::pose_from_world(const std::vector<Mat34>& world) {
    if (world.size() == world_.size()) world_ = world;
    skin_meshes(model_, inverse_bind_, world_, skinned_);
}

float SceneModel::lowest_z() const {
    float low = FLT_MAX;
    for (const GrnPass& pass : model_.passes) {
        if (pass.material < 0 || model_.materials[size_t(pass.material)].texture < 0) continue;  // wie draw
        for (const GrnPassTriangle& pt : pass.triangles)
            for (uint32_t p : model_.meshes[pass.mesh].triangles[pt.triangle].position)
                low = (std::min)(low, skinned_[pass.mesh].positions[p].z);
    }
    return low == FLT_MAX ? 0.0f : low;
}

void SceneModel::draw_effect_layer(Renderer& r, const TexRef& main) {
    size_t front = 0;
    under_.clear();
    for (size_t i = 0; i + 2 < verts_.size(); i += 3) {
        const Vertex &a = verts_[i], &b = verts_[i + 1], &c = verts_[i + 2];
        if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) >= 0) continue;  // Rückseite
        for (size_t k = 0; k < 3; ++k) {
            const Vertex v = verts_[i + k];
            verts_[front++] = v;
            Vertex u = v;
            u.u = (v.u - main.u0) / main.su;  // Lage im Seitenatlas zurückrechnen
            u.v = (v.v - main.v0) / main.sv;
            u.color = 0xFFFFFFFFu;
            under_.push_back(u);
        }
    }
    verts_.resize(front);
    r.set_alpha_test(false, 0x40);
    if (!under_.empty())
        r.draw_triangles(effect_layer, under_.data(), int(under_.size()), BlendMode::Alpha, DepthMode::Test);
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
    last_has_head = head_bone_ >= 0;
    if (last_has_head) {
        const Mat34& head = world_[size_t(head_bone_)];
        const Vec3 p = rotate(Vec3{head.m[3], head.m[7], head.m[11]});
        last_head_x = ox + s * p.x;
        last_head_y = oy - s * (-vs * p.y + vc * (p.z + h));
    }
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
            uint32_t index = 0;
            ti = lookup.locate_index(model_.textures[size_t(mat->texture)].name, &index) ? int(index) : -1;
        }
        const int use = texture_override >= 0 ? texture_override : ti >= 0 ? ti : texture_fallback;
        const TexRef* tr = use >= 0 ? pages.get(uint32_t(use), false) : nullptr;
        // Modelltexturen wiederholen sich (UVs außerhalb 0..1). Nicht auf einer Seitentextur und nicht bei Größen,
        // die keine Zweierpotenz sind (BOTTLE.TGA 160 x 128): ältere Karten füllen die auf, dann liefe es ins Leere.
        r.set_wrap(tr && tr->su == 1.0f && tr->sv == 1.0f && (tr->width & (tr->width - 1)) == 0 &&
                   (tr->height & (tr->height - 1)) == 0);
        const GrnMesh& mesh = model_.meshes[pass.mesh];
        const std::vector<Vec3>& pos = skinned_[pass.mesh].positions;
        const std::vector<Mat34>& mats = skinned_[pass.mesh].matrices;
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
        const bool layered = effect_layer && tr && !verts_.empty();
        if (layered) draw_effect_layer(r, *tr);
        if (!verts_.empty())
            r.draw_triangles(tr ? tr->id : 0, verts_.data(), int(verts_.size()), BlendMode::Alpha,
                             DepthMode::TestWrite);
        if (layered) r.set_alpha_test(true, 0x40);
    }
    r.set_wrap(false);
    r.set_alpha_test(false, 0x40);
}

}  // namespace sacred::scene
