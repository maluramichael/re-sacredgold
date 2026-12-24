#include "scene/scene_model.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "model/item_effect.h"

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
    binding_ = motion_ ? binding_for(motion_) : AnimationBinding{};
}

const std::vector<uint32_t>& SceneModel::pass_positions(size_t pass) {
    pass_positions_.resize(model_.passes.size());
    std::vector<uint32_t>& out = pass_positions_[pass];
    if (!out.empty()) return out;
    const GrnPass& p = model_.passes[pass];
    for (const GrnPassTriangle& pt : p.triangles)
        for (const auto i : model_.meshes[p.mesh].triangles[pt.triangle].position) out.push_back(uint32_t(i));
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

const AnimationBinding& SceneModel::binding_for(const std::shared_ptr<const GrnFile>& motion) {
    for (const auto& b : bindings_)
        if (b.first == motion) return b.second;
    bindings_.emplace_back(motion, bind_animation(model_.skeleton, *motion));
    return bindings_.back().second;
}

namespace {

float looped(float time, float duration) {
    if (duration <= 0) return 0;
    const float t = std::fmod(time, duration);
    return t < 0 ? t + duration : t;
}

}  // namespace

void SceneModel::pose_blend(const std::shared_ptr<const GrnFile>& from, float from_time, float time, float weight) {
    if (!from || !motion_ || weight >= 1) {
        pose(time);
        return;
    }
    if (from != from_motion_) {
        from_motion_ = from;
        from_binding_ = binding_for(from);
    }
    blend_world(model_.skeleton,
                PoseSource{&from->animation, &from_binding_, looped(from_time, from->animation.duration)},
                PoseSource{&motion_->animation, &binding_, looped(time, duration())}, weight, scale_, world_);
    skin_meshes(model_, inverse_bind_, world_, skinned_);
}

void SceneModel::pose(float time) {
    const float t = looped(time, duration());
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

const TexRef* SceneModel::shimmer_texture(int index, TextureLookup& lookup, TexturePages& pages) {
    if (index < 0) return nullptr;
    const uint32_t key = 0x80000000u | uint32_t(index);  // apart from the keys of the effect layers
    shimmer_ref_ = TexRef();
    shimmer_ref_.id = pages.animated(key);
    const Image* piece = lookup.get_by_index(uint32_t(index));
    if (!piece) return nullptr;
    shimmer_ref_.width = piece->width;
    shimmer_ref_.height = piece->height;
    if (!shimmer_ref_.id) {
        const Image own = *piece;  // the next lookup may move it
        const Image* shade = lookup.get("GRN_SHADETEXTURE04");
        if (!shade) return nullptr;
        Image light;
        compose_shimmer(own, *shade, light);
        shimmer_ref_.id = pages.animated(key, light);
    }
    return shimmer_ref_.id ? &shimmer_ref_ : nullptr;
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

void SceneModel::draw_glow(Renderer& r, const TexRef& main) {
    under_ = verts_;
    for (Vertex& v : under_) {
        v.u = (v.u - main.u0) / main.su * 3.0f;
        v.v = (v.v - main.v0) / main.sv * 3.0f;
        v.color = glow_color_;
    }
    r.set_wrap(true);
    r.set_alpha_test(false, 0x40);
    r.draw_triangles(glow_layer_, under_.data(), int(under_.size()), BlendMode::Additive, DepthMode::Test);
}

namespace {
// Schatten liegen hinter allen Modellen (deren z um 0,5 liegt) und vor dem gelöschten Z-Puffer.
constexpr float kShadowZ = 0.999f;
}  // namespace

void SceneModel::draw_shadow(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                             double dir_a, double dir_b) {
    if (!r.rasterizes()) return;
    const float s = float(game::kModelPixels * v.zoom);
    const float ox = float(v.screen_x(foot_wx)), oy = float(v.screen_y(foot_wy));
    const float a = float(dir_a), b = float(dir_b), h = float(height_units);
    const float vs = float(game::kViewSin), vc = float(game::kViewCos);
    verts_.clear();
    for (const GrnPass& pass : model_.passes) {
        if (pass.material < 0 || model_.materials[size_t(pass.material)].texture < 0) continue;  // wie draw
        const std::vector<Vec3>& pos = skinned_[pass.mesh].positions;
        for (const GrnPassTriangle& pt : pass.triangles) {
            for (uint32_t index : model_.meshes[pass.mesh].triangles[pt.triangle].position) {
                const Vec3 p = pos[index];
                const float x = a * p.x + b * p.y + 0.5f * p.z, y = b * p.x - a * p.y - 0.5f * p.z;
                Vertex vx;
                vx.x = ox + s * x;
                vx.y = oy - s * (-vs * y + vc * h);
                vx.z = kShadowZ;
                vx.color = 0xAA000000u;  // Textur +0x9C (WEATHER_RAIN01): schwarz, Alpha 170 in allen Texeln
                verts_.push_back(vx);
            }
        }
    }
    r.set_alpha_test(false, 0x40);
    if (!verts_.empty()) r.draw_triangles(0, verts_.data(), int(verts_.size()), BlendMode::Alpha, DepthMode::Once);
}

void SceneModel::draw_shadow_dots(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                                  double dir_a, double dir_b, float size, TextureLookup& lookup,
                                  TexturePages& pages) const {
    if (!r.rasterizes()) return;
    uint32_t index = 0;
    if (!lookup.locate_index("SHADOWDOT", &index)) return;
    const TexRef* tr = pages.get(index, false);
    if (!tr) return;
    const float s = float(game::kModelPixels * v.zoom);
    const float ox = float(v.screen_x(foot_wx)), oy = float(v.screen_y(foot_wy));
    const float a = float(dir_a), b = float(dir_b), h = float(height_units);
    const float vs = float(game::kViewSin), vc = float(game::kViewCos);
    // Lage eines Knochens auf dem Boden (x rechts, y zum Betrachter); fehlt er, gilt (fx, fy).
    auto bone = [&](const char* name, float fx, float fy, float& x, float& y) {
        x = fx;
        y = fy;
        for (size_t i = 0; i < model_.skeleton.size() && i < world_.size(); ++i) {
            if (model_.skeleton[i].name != name) continue;
            const Vec3 p = world_[i].transform_point(Vec3{});
            x = a * p.x + b * p.y;
            y = b * p.x - a * p.y;
            return;
        }
    };
    float rx = 0, ry = 0, lx = 0, ly = 0, mx = 0, my = 0;
    bone("__Root", 0, 0, rx, ry);
    bone("Bip01 R Foot", rx, ry, mx, my);
    bone("Bip01 L Foot", rx, ry, lx, ly);
    // Halbe Seite 0,6 x Größe an der Wurzel, zwei Drittel davon halbwegs zu den Füßen, zwei Drittel davon an ihnen.
    const float h0 = 0.6f * size, h1 = h0 * 2.0f / 3.0f, h2 = h1 * 2.0f / 3.0f;
    const float dots[5][3] = {{rx, ry, h0},
                              {(rx + mx) * 0.5f, (ry + my) * 0.5f, h1},
                              {(rx + lx) * 0.5f, (ry + ly) * 0.5f, h1},
                              {mx, my, h2},
                              {lx, ly, h2}};
    std::vector<Vertex> quads;
    for (const auto& d : dots) {
        Vertex q[4];
        for (int c = 0; c < 4; ++c) {
            const float cx = (c & 1) ? 1.0f : -1.0f, cy = (c & 2) ? 1.0f : -1.0f;
            const float x = d[0] + cx * d[2], y = d[1] + cy * d[2];
            q[c] = Vertex{ox + s * x,
                          oy - s * (-vs * y + vc * h),
                          kShadowZ,
                          tr->map_u(cx * 0.5f + 0.5f),
                          tr->map_v(cy * 0.5f + 0.5f),
                          0x50000000u};
        }
        for (int c : {0, 1, 2, 1, 2, 3}) quads.push_back(q[c]);
    }
    r.set_filter(TextureFilter::Linear);
    r.set_alpha_test(false, 0x40);
    r.draw_triangles(tr->id, quads.data(), int(quads.size()), BlendMode::Alpha, DepthMode::Test);
}

void SceneModel::draw(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                      double dir_a, double dir_b, TextureLookup& lookup, TexturePages& pages) {
    const float s = float(game::kModelPixels * v.zoom);
    const float ox = float(v.screen_x(foot_wx)), oy = float(v.screen_y(foot_wy));
    const float a = float(dir_a), b = float(dir_b), h = float(height_units);
    const float vs = float(game::kViewSin), vc = float(game::kViewCos);
    // Zum Licht hin im Rahmen der Modelle (x rechts, y zum Betrachter, z oben), siehe scene_model.h.
    const Vec3 to_light = normalize(Vec3{-1.0f, 1.0f, 3.0f});
    const float ambient = 0.7f * ambient_share;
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
    // Without pixels (headless run) only the hit frame is needed: no shading, no layers.
    const bool pixels = r.rasterizes();
    r.set_filter(TextureFilter::Linear);
    r.set_alpha_test(!shimmer_, 0x40);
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
        const TexRef* tr = shimmer_   ? shimmer_texture(use, lookup, pages)
                           : use >= 0 ? pages.get(uint32_t(use), false)
                                      : nullptr;
        if (shimmer_ && !tr) continue;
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
        if (!pixels) {
            for (const uint32_t i : pass_positions(pi)) {
                const Vec3 p = rotate(pos[i]);
                const float x = ox + s * p.x;
                const float y = oy - s * (-vs * p.y + vc * (p.z + h));
                last_x0 = (std::min)(last_x0, x);
                last_x1 = (std::max)(last_x1, x);
                last_y0 = (std::min)(last_y0, y);
                last_y1 = (std::max)(last_y1, y);
            }
            last_triangles += uint32_t(pass.triangles.size());
            continue;
        }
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
                last_x0 = (std::min)(last_x0, vx.x);
                last_x1 = (std::max)(last_x1, vx.x);
                last_y0 = (std::min)(last_y0, vx.y);
                last_y1 = (std::max)(last_y1, vx.y);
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
                const float light = (std::min)(1.0f, ambient + (std::max)(0.0f, dot(n, to_light)));
                const uint32_t l = uint32_t(std::lround(light * 255.0f));
                vx.color = shimmer_ ? shimmer_ : 0xFF000000u | l << 16 | l << 8 | l;
                verts_.push_back(vx);
            }
            ++last_triangles;
        }
        const bool layered = effect_layer && tr && !verts_.empty();
        if (layered) draw_effect_layer(r, *tr);
        if (!verts_.empty())
            r.draw_triangles(tr ? tr->id : 0, verts_.data(), int(verts_.size()),
                             shimmer_ ? BlendMode::Additive : BlendMode::Alpha, DepthMode::TestWrite);
        if (layered) r.set_alpha_test(true, 0x40);
        if (glow_layer_ && tr && !verts_.empty()) {
            draw_glow(r, *tr);
            r.set_alpha_test(!shimmer_, 0x40);
        }
    }
    r.set_wrap(false);
    r.set_alpha_test(false, 0x40);
}

}  // namespace sacred::scene
