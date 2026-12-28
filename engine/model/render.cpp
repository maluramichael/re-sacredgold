#include "model/render.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "assets/texture.h"

namespace sacred {

void TextureLookup::add_archive(const TextureArchive* archive) {
    const size_t a = set_.archives();
    set_.add(archive);
    // Vorwärts eintragen und überschreiben: der letzte Eintrag gleichen Namens gewinnt.
    for (uint32_t i = 0; i < archive->count(); ++i) {
        const TextureInfo& t = archive->info(i);
        if (t.name.empty()) continue;
        index_[to_upper_ascii(t.name)] = {a, i};
    }
}

bool TextureLookup::locate(const std::string& name, size_t* archive, uint32_t* index) const {
    if (name.empty()) return false;
    const auto it = index_.find(to_upper_ascii(name) + ".TGA");
    if (it == index_.end()) return false;
    if (archive) *archive = it->second.first;
    if (index) *index = it->second.second;
    return true;
}

bool TextureLookup::locate_index(const std::string& name, uint32_t* index) const {
    size_t a = 0;
    uint32_t local = 0;
    if (!locate(name, &a, &local)) return false;
    *index = set_.index_of(a, local);
    return true;
}

const TextureLookup::Cached& TextureLookup::cached(const std::string& key, const TextureArchive& archive,
                                                   uint32_t entry) {
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        auto image = std::make_shared<const Image>(archive.decode(entry));
        it = cache_.try_emplace(key).first;
        it->second.image = std::move(image);
    }
    it->second.used.store(clock_, std::memory_order_relaxed);
    return it->second;
}

std::shared_ptr<const Image> TextureLookup::share_by_index(uint32_t index) {
    const TextureArchive* a = nullptr;
    uint32_t local = 0;
    if (!set_.resolve(index, &a, &local)) return nullptr;
    const Cached& c = cached("#" + std::to_string(index), *a, local);
    return c.image->empty() ? nullptr : c.image;
}

const Image* TextureLookup::get_by_index(uint32_t index) {
    return share_by_index(index).get();  // the cache keeps it until trim()
}

const Image* TextureLookup::get(const std::string& name) {
    size_t a = 0;
    uint32_t i = 0;
    if (!locate(name, &a, &i)) return nullptr;
    const Cached& c = cached(to_upper_ascii(name), set_.archive(a), i);
    return c.image->empty() ? nullptr : c.image.get();
}

size_t TextureLookup::cached_bytes() const {
    size_t n = 0;
    for (const auto& kv : cache_) n += kv.second.image->pixels.size() * sizeof(uint32_t);
    return n;
}

void TextureLookup::trim(size_t budget_bytes) {
    ++clock_;
    size_t bytes = cached_bytes();
    while (bytes > budget_bytes) {
        const auto oldest = std::min_element(cache_.begin(), cache_.end(), [](const auto& x, const auto& y) {
            return x.second.used.load(std::memory_order_relaxed) < y.second.used.load(std::memory_order_relaxed);
        });
        bytes -= oldest->second.image->pixels.size() * sizeof(uint32_t);
        cache_.erase(oldest);
        ++evictions_;
    }
}

Mat34 Camera::view() const {
    const Vec3 f = normalize(target - eye);
    Vec3 r = normalize(cross(f, up));
    if (length(r) < 1e-6f) r = Vec3{0, 1, 0};
    const Vec3 u = cross(r, f);
    Mat34 m;
    const Vec3 rows[3] = {r, u, f * -1.0f};
    for (int i = 0; i < 3; ++i) {
        m.m[i * 4 + 0] = rows[i].x;
        m.m[i * 4 + 1] = rows[i].y;
        m.m[i * 4 + 2] = rows[i].z;
        m.m[i * 4 + 3] = -dot(rows[i], eye);
    }
    return m;
}

Mat34 blend_matrix(const GrnMesh& mesh, uint32_t position, const std::vector<Mat34>& skin) {
    if (skin.empty()) return Mat34{};
    if (mesh.rigid() || position + 1 >= mesh.weight_start.size()) return skin[0];
    Mat34 r;
    std::fill(r.m, r.m + 12, 0.0f);
    for (uint32_t k = mesh.weight_start[position]; k < mesh.weight_start[position + 1]; ++k) {
        const GrnWeight& w = mesh.weights[k];
        if (w.local_bone >= skin.size()) continue;
        const Mat34& m = skin[w.local_bone];
        for (int e = 0; e < 12; ++e) r.m[e] += m.m[e] * w.weight;
    }
    return r;
}

namespace {

bool mesh_drawn(const GrnFile& f, uint32_t mesh, bool color_passes) {
    for (const GrnPass& p : f.passes) {
        if (p.mesh != mesh) continue;
        if (color_passes) return true;
        if (p.material >= 0 && f.materials[size_t(p.material)].texture >= 0) return true;
    }
    return false;
}

}  // namespace

ModelInstance::ModelInstance(GrnFile model, float scale) : model_(std::move(model)), scale_(scale) {
    if (scale_ != 1.0f)
        for (GrnMesh& m : model_.meshes)
            for (Vec3& p : m.positions) p = p * scale_;
    const std::vector<Mat34> bind = bind_pose_world(model_.skeleton, scale_);
    inverse_bind_.resize(bind.size());
    for (size_t b = 0; b < bind.size(); ++b) inverse_bind_[b] = inverse(bind[b]);
    bind_world_ = bind;
    world_ = bind;
    skinned_.resize(model_.meshes.size());

    bmin_ = Vec3{FLT_MAX, FLT_MAX, FLT_MAX};
    bmax_ = Vec3{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    bool any = false;
    auto grow = [&](Vec3 p) {
        bmin_ = Vec3{(std::min)(bmin_.x, p.x), (std::min)(bmin_.y, p.y), (std::min)(bmin_.z, p.z)};
        bmax_ = Vec3{(std::max)(bmax_.x, p.x), (std::max)(bmax_.y, p.y), (std::max)(bmax_.z, p.z)};
        any = true;
    };
    used_.resize(model_.meshes.size());
    for (uint32_t m = 0; m < model_.meshes.size(); ++m) {
        if (!mesh_drawn(model_, m, false)) continue;
        // Nur Positionen, die ein Durchgang benutzt (unbenutzte liegen am Ursprung, OpenSacred §4.5).
        std::vector<char> used(model_.meshes[m].positions.size(), 0);
        for (const GrnPass& p : model_.passes)
            if (p.mesh == m)
                for (const GrnPassTriangle& pt : p.triangles)
                    for (uint32_t pi : model_.meshes[m].triangles[pt.triangle].position) used[pi] = 1;
        for (uint32_t i = 0; i < used.size(); ++i)
            if (used[i]) {
                used_[m].push_back(i);
                grow(model_.meshes[m].positions[i]);
            }
    }
    if (!any)
        for (const Mat34& w : bind) grow(Vec3{w.m[3], w.m[7], w.m[11]});
    if (!any) bmin_ = bmax_ = Vec3{0, 0, 0};
    update(0);
}

bool ModelInstance::posed_bounds(Vec3* mn, Vec3* mx) const {
    bool any = false;
    Vec3 a{FLT_MAX, FLT_MAX, FLT_MAX}, b{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (size_t m = 0; m < used_.size(); ++m)
        for (uint32_t i : used_[m]) {
            const Vec3 p = skinned_[m].positions[i];
            a = Vec3{(std::min)(a.x, p.x), (std::min)(a.y, p.y), (std::min)(a.z, p.z)};
            b = Vec3{(std::max)(b.x, p.x), (std::max)(b.y, p.y), (std::max)(b.z, p.z)};
            any = true;
        }
    if (any) {
        *mn = a;
        *mx = b;
    }
    return any;
}

void ModelInstance::set_animation(std::shared_ptr<const GrnFile> motion) {
    motion_ = std::move(motion);
    binding_ = motion_ ? bind_animation(model_.skeleton, *motion_) : AnimationBinding{};
}

void ModelInstance::clear_animation() {
    motion_.reset();
    binding_ = AnimationBinding{};
}

void ModelInstance::update(float time) {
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

void ModelInstance::pose_from_world(const std::vector<Mat34>& world) {
    if (world.size() == world_.size()) world_ = world;
    skin_meshes(model_, inverse_bind_, world_, skinned_);
}

void skin_meshes(const GrnFile& model, const std::vector<Mat34>& inverse_bind, const std::vector<Mat34>& world,
                 std::vector<SkinnedMesh>& out) {
    out.resize(model.meshes.size());
    std::vector<Mat34> skin;
    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const GrnMesh& mesh = model.meshes[m];
        skin.resize(mesh.bones.size());
        for (size_t k = 0; k < mesh.bones.size(); ++k) {
            const uint32_t b = mesh.bones[k].bone;
            skin[k] = b < world.size() ? world[b] * inverse_bind[b] : Mat34{};
        }
        SkinnedMesh& sm = out[m];
        sm.positions.resize(mesh.positions.size());
        sm.matrices.resize(mesh.positions.size());
        for (uint32_t p = 0; p < mesh.positions.size(); ++p) {
            sm.matrices[p] = blend_matrix(mesh, p, skin);
            sm.positions[p] = sm.matrices[p].transform_point(mesh.positions[p]);
        }
    }
}

namespace {

// Licht je Ecke mit schon normierten Lichtrichtungen (draw() normiert sie einmal, nicht je Ecke).
Vec3 shade(const DrawOptions& opt, const Vec3 (&dir)[2], Vec3 n) {
    Vec3 c = opt.ambient;
    for (int i = 0; i < 2; ++i) c = c + opt.lights[i].color * (std::max)(0.0f, dot(n, dir[i]));
    return {(std::min)(1.0f, c.x), (std::min)(1.0f, c.y), (std::min)(1.0f, c.z)};
}

}  // namespace

Vec3 vertex_light(const DrawOptions& opt, Vec3 n) {
    const Vec3 dir[2] = {normalize(opt.lights[0].to_light), normalize(opt.lights[1].to_light)};
    return shade(opt, dir, n);
}

namespace {

// true, wenn das Dreieck sicher keine Zeile dieses Fadens (row_start, row_step) trifft: spart Licht und Aufstellung.
// Nur bei kleinen Dreiecken ganz vor der Nahebene; Rand von einer Zeile gegen Rundung.
bool rows_missed(const ModelRasterState& rs, int height, const ModelVertex (&v)[3]) {
    if (rs.row_step <= 1) return false;
    float lo = 1e30f, hi = -1e30f;
    for (const ModelVertex& p : v) {
        const float w = -p.view.z;
        if (w < rs.near_z) return false;
        const float y = (0.5f - rs.focal_y * p.view.y / w * 0.5f) * float(height);
        lo = (std::min)(lo, y);
        hi = (std::max)(hi, y);
    }
    if (!(hi - lo < float(rs.row_step - 3)) || !(lo > -1e6f) || !(hi < 1e6f)) return false;
    const int a = int(std::floor(lo)) - 1, b = int(std::ceil(hi)) + 1;
    for (int y = a; y <= b; ++y)
        if (((y % rs.row_step) + rs.row_step) % rs.row_step == rs.row_start) return false;
    return true;
}

}  // namespace

DrawStats ModelInstance::draw(RenderTarget& rt, const Camera& cam, TextureLookup& textures,
                              const DrawOptions& opt) const {
    DrawStats st;
    const Mat34 view = cam.view();
    ModelRasterState rs;
    const float aspect = rt.color.height ? float(rt.color.width) / float(rt.color.height) : 1.0f;
    rs.focal_y = 1.0f / std::tan(cam.fov_y * 0.5f);
    rs.focal_x = rs.focal_y / aspect;
    rs.near_z = cam.near_z;
    rs.alpha_ref = opt.alpha_ref;
    rs.row_start = opt.row_start;
    rs.row_step = opt.row_step;
    const Vec3 light_dir[2] = {normalize(opt.lights[0].to_light), normalize(opt.lights[1].to_light)};

    // Licht je (Position, Normale), nur einmal je Netz gerechnet statt je Dreieck (eine Ecke gehört zu etwa sechs).
    struct LitVertex {
        uint32_t normal = UINT32_MAX;
        Vec3 light;
    };
    std::vector<std::vector<LitVertex>> lit_cache(model_.meshes.size());
    const GrnMesh* cur_mesh = nullptr;
    const SkinnedMesh* cur_skin = nullptr;
    std::vector<LitVertex>* cur_lit = nullptr;
    auto vertex_lit = [&](const GrnTriangle& tri, int c, const Vec3(&wp)[3]) {
        const uint32_t pos = tri.position[c];
        LitVertex& lv = (*cur_lit)[pos];
        if (lv.normal == tri.normal[c]) return lv.light;
        Vec3 n = tri.normal[c] < cur_mesh->normals.size()
                     ? normalize(cur_skin->matrices[pos].transform_vector(cur_mesh->normals[tri.normal[c]]))
                     : Vec3{};
        const bool fallback = length(n) < 0.5f;
        if (fallback) n = normalize(cross(wp[1] - wp[0], wp[2] - wp[0]));  // Länge 0 (868 im Spiel): Dreiecksnormale
        const Vec3 light = shade(opt, light_dir, normalize(view.transform_vector(n)));
        if (!fallback) {  // die Dreiecksnormale gilt nur für dieses Dreieck
            lv.normal = tri.normal[c];
            lv.light = light;
        }
        return light;
    };

    for (const GrnPass& pass : model_.passes) {
        const GrnMesh& mesh = model_.meshes[pass.mesh];
        cur_mesh = &mesh;
        cur_skin = &skinned_[pass.mesh];
        cur_lit = &lit_cache[pass.mesh];
        if (cur_lit->empty()) cur_lit->resize(mesh.positions.size());
        const SkinnedMesh& sm = skinned_[pass.mesh];
        const GrnMaterial* mat = pass.material >= 0 ? &model_.materials[size_t(pass.material)] : nullptr;
        const bool textured = mat && mat->texture >= 0;
        if (!textured && !opt.draw_color_passes) continue;
        rs.texture = nullptr;
        rs.flat_color = 0xffc8c8c8u;
        if (textured) {
            rs.texture =
                texture_override_ ? texture_override_ : textures.get(model_.textures[size_t(mat->texture)].name);
            if (!rs.texture) rs.texture = texture_image_;  // Items.pak +0x08 als Rückfall (wie scene_model)
            if (!rs.texture) ++st.missing_textures;
        } else if (mat && mat->has_color) {
            auto ch = [](float v) { return round_u8(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
            rs.flat_color = 0xff000000u | ch(mat->color[0]) << 16 | ch(mat->color[1]) << 8 | ch(mat->color[2]);
        }
        ++st.passes;
        const bool layered = textured && effect_layer_ && !effect_layer_->empty();
        const Image* main_texture = rs.texture;
        const std::vector<Vec3>* uvs = nullptr;
        if (!pass.uv.constant && pass.uv.set < mesh.tex_coord_sets.size()) uvs = &mesh.tex_coord_sets[pass.uv.set];
        // Mit Unterlage zwei Gänge wie 0x406510: erst sie (ohne Licht, ohne Tiefe zu schreiben), dann das Teil.
        for (int layer = layered ? 0 : 1; layer < 2; ++layer) {
            rs.texture = layer == 0 ? effect_layer_ : main_texture;
            rs.depth_write = layer == 1;
            rs.alpha_test = !layered;
            rs.cull_back = layered;
            for (const GrnPassTriangle& pt : pass.triangles) {
                const GrnTriangle& tri = mesh.triangles[pt.triangle];
                ModelVertex v[3];
                Vec3 wp[3];
                for (int c = 0; c < 3; ++c) wp[c] = sm.positions[tri.position[c]];
                for (int c = 0; c < 3; ++c) v[c].view = view.transform_point(wp[c]);
                if (rows_missed(rs, rt.color.height, v)) continue;
                for (int c = 0; c < 3; ++c) {
                    if (uvs && pt.uv_index[c] < uvs->size()) {
                        v[c].u = (*uvs)[pt.uv_index[c]].x;
                        v[c].v = (*uvs)[pt.uv_index[c]].y;
                    }
                    if (opt.lighting && layer == 1) v[c].light = vertex_lit(tri, c, wp);
                }
                const uint32_t pixels = draw_triangle(rt, rs, v[0], v[1], v[2]);
                if (layer == 1) {
                    st.pixels += pixels;
                    ++st.triangles;
                }
            }
        }
    }
    if (opt.skeleton) {
        for (size_t b = 1; b < world_.size(); ++b) {
            const Mat34& w = world_[b];
            const Mat34& p = world_[model_.skeleton[b].parent];
            draw_line(rt, rs, view.transform_point(Vec3{p.m[3], p.m[7], p.m[11]}),
                      view.transform_point(Vec3{w.m[3], w.m[7], w.m[11]}), 0xffffd040u);
        }
    }
    return st;
}

}  // namespace sacred
