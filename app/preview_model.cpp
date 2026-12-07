// Prüfansicht Modelle (Meilenstein 4): "sacred.exe -preview model [-model <name|nummer>] [-motion <name|nummer>]
//   [-slot <platz>] [-yaw <grad>] [-pitch <grad>] [-zoom <faktor>] [-time <sekunden>] [-speed <faktor>]
//   [-skeleton] [-all-passes]".
// Granny-Modell aus PAK/models.pak (und models03.pak) mit Texturen aus PAK/texture.pak, CPU-Skinning und
// eigenem Software-Rasterizer (engine/model). Nummern sind Eintragsnummern in models.pak.
// Tasten: Pfeile links/rechts drehen, auf/ab neigen, Bild auf/ab blättert Modelle, Leertaste oder N nächste
// Bewegung des Modells, B vorige, +/- Abstand, K Skelett, P Pause, Esc beendet.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/log.h"
#include "model/mdl.h"
#include "model/render.h"
#include "platform/window.h"
#include "preview.h"

namespace sacred {
namespace {

struct Ref {
    size_t pak = 0;
    uint32_t entry = 0;
};

bool is_number(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

class ModelViewer {
public:
    explicit ModelViewer(const Vfs& vfs) {
        paks_.push_back(std::make_unique<ModelPak>(vfs.require("PAK/models.pak")));
        const std::string extra = vfs.find("PAK/models03.pak");
        if (!extra.empty()) paks_.push_back(std::make_unique<ModelPak>(extra));
        tex_main_ = std::make_unique<TextureArchive>(vfs.require("PAK/texture.pak"));
        textures_.add_archive(tex_main_.get());
        const std::string tex_extra = vfs.find("PAK/texture03.pak");
        if (!tex_extra.empty()) {
            tex_add_ = std::make_unique<TextureArchive>(tex_extra);
            textures_.add_archive(tex_add_.get());
        }
        for (size_t p = 0; p < paks_.size(); ++p)
            for (uint32_t i = 0; i < paks_[p]->model_count(); ++i)
                if (paks_[p]->entry(i).data_size) models_.push_back({p, i});
        log_line("Modelle: %zu in %zu Archiven, Texturen: %u", models_.size(), paks_.size(), tex_main_->count());
    }

    // Name oder Nummer (Eintrag in models.pak) eines Modells oder einer Bewegung.
    bool resolve(const std::string& what, bool model, Ref* out) const {
        if (is_number(what)) {
            const uint32_t i = uint32_t(std::strtoul(what.c_str(), nullptr, 10));
            if (i >= paks_[0]->count() || paks_[0]->entry(i).is_model != model) return false;
            *out = {0, i};
            return true;
        }
        for (size_t p = 0; p < paks_.size(); ++p) {
            const int i = paks_[p]->find(what, model);
            if (i >= 0) {
                *out = {p, uint32_t(i)};
                return true;
            }
        }
        return false;
    }

    void load_model(size_t list_index) {
        current_ = list_index % models_.size();
        const Ref r = models_[current_];
        const MdlEntry& e = paks_[r.pak]->entry(r.entry);
        try {
            const std::vector<uint8_t> data = paks_[r.pak]->read_grn(r.entry);
            instance_ = std::make_unique<ModelInstance>(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
        } catch (const std::exception& ex) {
            log_line("Modell %u (%s): %s", r.entry, e.name.c_str(), ex.what());
            instance_.reset();
        }
        // Bewegungen der Plätze, jede einmal, in Platzreihenfolge.
        motions_.clear();
        std::set<uint32_t> seen;
        for (uint32_t s = 0; s < 256; ++s) {
            const uint32_t ord = e.slots[s];
            if (!ord || seen.count(ord)) continue;
            const int m = paks_[r.pak]->motion_entry(ord);
            if (m < 0) continue;
            seen.insert(ord);
            motions_.push_back({r.pak, uint32_t(m)});
        }
        motion_ = -1;
        textures_.clear_cache();
        frame_camera();
        if (instance_)
            for (const GrnPass& ps : instance_->model().passes) {
                const GrnMesh& mesh = instance_->model().meshes[ps.mesh];
                const GrnMaterial& mat = instance_->model().materials[size_t(ps.material)];
                Vec3 a{1e30f, 1e30f, 1e30f}, b{-1e30f, -1e30f, -1e30f};
                for (const GrnPassTriangle& pt : ps.triangles)
                    for (uint32_t pi : mesh.triangles[pt.triangle].position) {
                        const Vec3 q = mesh.positions[pi];
                        a = Vec3{(std::min)(a.x, q.x), (std::min)(a.y, q.y), (std::min)(a.z, q.z)};
                        b = Vec3{(std::max)(b.x, q.x), (std::max)(b.y, q.y), (std::max)(b.z, q.z)};
                    }
                log_line("  Durchgang: Netz %s, %zu Dreiecke, Textur %s, Hülle (%.1f %.1f %.1f)..(%.1f %.1f %.1f)",
                         mesh.name.c_str(), ps.triangles.size(),
                         mat.texture >= 0 ? instance_->model().textures[size_t(mat.texture)].name.c_str() : "-",
                         double(a.x), double(a.y), double(a.z), double(b.x), double(b.y), double(b.z));
            }
        log_line("Modell %u %s: %zu Netze, %zu Durchgänge, %zu Knochen, %zu Bewegungen, Maßstab %.2f", r.entry,
                 e.name.c_str(), instance_ ? instance_->model().meshes.size() : 0,
                 instance_ ? instance_->model().passes.size() : 0, instance_ ? instance_->model().skeleton.size() : 0,
                 motions_.size(), double(e.scale[0]));
    }

    bool select_model(const Ref& r) {
        for (size_t k = 0; k < models_.size(); ++k)
            if (models_[k].pak == r.pak && models_[k].entry == r.entry) {
                load_model(k);
                return true;
            }
        return false;
    }

    void set_motion(const Ref& r, int list_index) {
        motion_ = list_index;
        motion_ref_ = r;
        if (!instance_) return;
        try {
            const std::vector<uint8_t> data = paks_[r.pak]->read_grn(r.entry);
            instance_->set_animation(std::make_shared<GrnFile>(parse_grn(ByteView(data.data(), data.size()))));
            frame_camera();
            log_line("Bewegung %u %s: %zu Spuren, %d Knochen gebunden, %.2f s", r.entry,
                     paks_[r.pak]->entry(r.entry).name.c_str(), instance_->motion()->animation.tracks.size(),
                     instance_->binding().bound, double(instance_->duration()));
        } catch (const std::exception& ex) {
            log_line("Bewegung %u: %s", r.entry, ex.what());
            instance_->clear_animation();
        }
    }

    void step_motion(int dir) {
        if (motions_.empty()) return;
        const int n = int(motions_.size());
        const int next = motion_ < 0 ? (dir > 0 ? 0 : n - 1) : ((motion_ + dir) % n + n) % n;
        set_motion(motions_[size_t(next)], next);
    }

    // Erste Bewegung des Platzes, sonst die erste vorhandene.
    void default_motion(int slot) {
        const Ref cur = models_[current_];
        const int m = paks_[cur.pak]->motion_entry(paks_[cur.pak]->entry(cur.entry).slots[size_t(slot)]);
        for (size_t j = 0; m > 0 && j < motions_.size(); ++j)
            if (motions_[j].entry == uint32_t(m)) return set_motion(motions_[j], int(j));
        if (!motions_.empty()) set_motion(motions_[0], 0);
    }

    // Kamera auf die Pose am Anfang der Bewegung ausrichten (Ruhelagen weichen oft stark ab).
    void frame_camera() {
        if (!instance_) return;
        Vec3 a = instance_->bounds_min(), b = instance_->bounds_max();
        instance_->update(0);
        instance_->posed_bounds(&a, &b);
        center_ = (a + b) * 0.5f;
        radius_ = (std::max)(1.0f, length(b - a) * 0.5f);
        ground_z_ = a.z;
    }

    void draw(RenderTarget& rt, float time) {
        rt.clear_gradient(0xff3a4048u, 0xff15171au);
        if (!instance_) return;
        instance_->update(time);
        Camera cam;
        cam.fov_y = 0.6f;
        const float dist = radius_ / std::tan(cam.fov_y * 0.5f) * 1.1f / zoom_;
        const float yaw = yaw_deg * 3.14159265f / 180.0f, pitch = pitch_deg * 3.14159265f / 180.0f;
        cam.target = center_;
        cam.eye =
            center_ + Vec3{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)} * dist;
        cam.near_z = (std::max)(0.05f, dist - radius_ * 4.0f);
        draw_ground(rt, cam);
        DrawOptions opt;
        opt.skeleton = skeleton;
        opt.draw_color_passes = all_passes;
        stats_ = instance_->draw(rt, cam, textures_, opt);
    }

    // Gitter auf Höhe der Füße (Hilfe für Neigung und Drehung, kein Spielinhalt).
    void draw_ground(RenderTarget& rt, const Camera& cam) {
        const Mat34 view = cam.view();
        ModelRasterState rs;
        const float aspect = float(rt.color.width) / float(rt.color.height);
        rs.focal_y = 1.0f / std::tan(cam.fov_y * 0.5f);
        rs.focal_x = rs.focal_y / aspect;
        rs.near_z = cam.near_z;
        const float step = radius_ / 4.0f, ext = radius_ * 1.5f;
        for (int k = -6; k <= 6; ++k) {
            const float o = float(k) * step;
            const uint32_t col = k == 0 ? 0xff707a84u : 0xff4a525au;
            draw_line(rt, rs, view.transform_point(Vec3{center_.x - ext, center_.y + o, ground_z_}),
                      view.transform_point(Vec3{center_.x + ext, center_.y + o, ground_z_}), col);
            draw_line(rt, rs, view.transform_point(Vec3{center_.x + o, center_.y - ext, ground_z_}),
                      view.transform_point(Vec3{center_.x + o, center_.y + ext, ground_z_}), col);
        }
    }

    std::string title() const {
        char buf[512];
        if (models_.empty()) return "Modelle";
        const Ref r = models_[current_];
        const MdlEntry& e = paks_[r.pak]->entry(r.entry);
        std::string mot = "Ruhelage";
        if (instance_ && instance_->motion() && motion_ref_.pak < paks_.size()) {
            char m[256];
            std::snprintf(m, sizeof(m), "%s (%d/%zu Knochen, %.2f s)",
                          paks_[motion_ref_.pak]->entry(motion_ref_.entry).name.c_str(), instance_->binding().bound,
                          instance_->model().skeleton.size(), double(instance_->duration()));
            mot = m;
        }
        std::snprintf(
            buf, sizeof(buf), "Sacred Gold (re-sacredgold): Modell %s%u %s | %s | %u Dreiecke, %u fehlende Texturen",
            r.pak ? "models03:" : "", r.entry, e.name.c_str(), mot.c_str(), stats_.triangles, stats_.missing_textures);
        return buf;
    }

    size_t current() const { return current_; }
    size_t model_list_size() const { return models_.size(); }

    float yaw_deg = 30, pitch_deg = 20;
    bool skeleton = false, all_passes = false;
    float zoom_ = 1;

private:
    std::vector<std::unique_ptr<ModelPak>> paks_;
    std::unique_ptr<TextureArchive> tex_main_, tex_add_;
    TextureLookup textures_;
    std::vector<Ref> models_;
    size_t current_ = 0;
    std::unique_ptr<ModelInstance> instance_;
    std::vector<Ref> motions_;

    int motion_ = -1;
    Ref motion_ref_{size_t(-1), 0};
    Vec3 center_;
    float radius_ = 50, ground_z_ = 0;
    DrawStats stats_;
};

int preview_model(const Options& opt, const Vfs& vfs) {
    ModelViewer viewer(vfs);
    const char* model_arg = arg_value("-model");
    const char* motion_arg = arg_value("-motion");
    const char* slot_arg = arg_value("-slot");
    const char* time_arg = arg_value("-time");
    const char* speed_arg = arg_value("-speed");
    if (const char* v = arg_value("-yaw")) viewer.yaw_deg = float(std::atof(v));
    if (const char* v = arg_value("-pitch")) viewer.pitch_deg = float(std::atof(v));
    if (const char* v = arg_value("-zoom")) viewer.zoom_ = (std::max)(0.05f, float(std::atof(v)));
    viewer.skeleton = arg_flag("-skeleton");
    viewer.all_passes = arg_flag("-all-passes");

    Ref r;
    // Vorgabe: die Seraphim, die Heldin des Startgebiets.
    if (!viewer.resolve(model_arg ? model_arg : "SERAPHIM.GRN", true, &r) || !viewer.select_model(r)) {
        log_line("Modell \"%s\" nicht gefunden, nehme das erste", model_arg ? model_arg : "SERAPHIM.GRN");
        viewer.load_model(0);
    }
    Ref m;
    if (motion_arg && viewer.resolve(motion_arg, false, &m))
        viewer.set_motion(m, -1);
    else
        viewer.default_motion(slot_arg ? std::clamp(std::atoi(slot_arg), 0, 255) : 1);

    const bool frozen = time_arg != nullptr;
    const float speed = speed_arg ? float(std::atof(speed_arg)) : 1.0f;
    float anim_time = frozen ? float(std::atof(time_arg)) : 0.0f;
    bool paused = false;
    bool prev[256] = {};
    RenderTarget rt;
    std::string shown_title;
    return run_image_view(opt, "Sacred Gold (re-sacredgold): Modelle", [&](Image& screen, Window& window, double dt) {
        auto pressed = [&](int vk) {
            const bool down = window.key_down(vk);
            const bool edge = down && !prev[vk & 255];
            prev[vk & 255] = down;
            return edge;
        };
        const float turn = float(dt) * 90.0f;
        if (window.key_down(VK_LEFT)) viewer.yaw_deg -= turn;
        if (window.key_down(VK_RIGHT)) viewer.yaw_deg += turn;
        if (window.key_down(VK_UP)) viewer.pitch_deg = (std::min)(89.0f, viewer.pitch_deg + turn);
        if (window.key_down(VK_DOWN)) viewer.pitch_deg = (std::max)(-89.0f, viewer.pitch_deg - turn);
        if (window.key_down(VK_ADD) || window.key_down(VK_OEM_PLUS)) viewer.zoom_ *= 1.0f + float(dt);
        if (window.key_down(VK_SUBTRACT) || window.key_down(VK_OEM_MINUS)) viewer.zoom_ /= 1.0f + float(dt);
        const size_t n = viewer.model_list_size();
        if (pressed(VK_NEXT)) {
            viewer.load_model((viewer.current() + 1) % n);
            viewer.default_motion(1);
        }
        if (pressed(VK_PRIOR)) {
            viewer.load_model((viewer.current() + n - 1) % n);
            viewer.default_motion(1);
        }
        if (pressed(VK_SPACE) | pressed('N')) viewer.step_motion(1);
        if (pressed('B')) viewer.step_motion(-1);
        if (pressed('K')) viewer.skeleton = !viewer.skeleton;
        if (pressed('P')) paused = !paused;
        if (!frozen && !paused) anim_time += float(dt) * speed;

        if (rt.color.width != screen.width || rt.color.height != screen.height) rt.resize(screen.width, screen.height);
        viewer.draw(rt, anim_time);
        screen.pixels = rt.color.pixels;
        const std::string t = viewer.title();
        if (t != shown_title) {
            SetWindowTextA(window.handle(), t.c_str());
            shown_title = t;
        }
        return true;
    });
}

}  // namespace

SACRED_PREVIEW("model",
               "Granny-Modelle aus PAK/models.pak [-model <name|nr>] [-motion <name|nr>] [-slot <platz>] [-yaw <grad>] "
               "[-pitch <grad>] [-zoom <f>] [-time <s>] [-speed <f>] [-skeleton] [-all-passes]",
               preview_model);

}  // namespace sacred
