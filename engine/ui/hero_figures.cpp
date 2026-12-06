#include "ui/hero_figures.h"

#include <cmath>
#include <exception>

#include "core/log.h"
#include "gamedata/items.h"
#include "model/equipment.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "model/render.h"

namespace sacred {
namespace {

constexpr float kDeg = 3.14159265f / 180.0f;

std::array<uint32_t, 8> table_items(uint32_t cls);

FigureDef fig(uint32_t cls, float x, float y, float z, float turn, float wl, float wt, float ww, float wh, int slot) {
    FigureDef d;
    d.hero_class = cls;
    d.position = Vec3{x, y, z};
    d.turn_deg = turn;
    d.window = RectF{wl, wt, ww, wh};
    d.motion_slot = slot;
    d.items = table_items(cls);
    return d;
}

// Item-Typen der Tabelle 0x9E3248 je Klasse (+0x04..+0x20), selbst an der Exe gelesen.
std::array<uint32_t, 8> table_items(uint32_t cls) {
    switch (cls) {
    case 2: return {1726, 0, 4054, 0, 0, 0, 0, 0};                   // Gladiator
    case 1: return {4008, 0, 4004, 4002, 4007, 4001, 4005, 4006};    // Seraphim
    case 9: return {1242, 1246, 1220, 1224, 1222, 1221, 1219, 0};    // Dämonin
    case 8: return {1853, 0, 3009, 3010, 3012, 3011, 3008, 0};       // Zwerg
    case 5: return {0, 1743, 0, 0, 0, 0, 0, 0};                      // Waldelfe
    case 3: return {1716, 0, 0, 0, 3219, 0, 0, 0};                   // Kampfmagier
    case 4: return {1865, 1862, 0, 0, 0, 0, 0, 0};                   // Dunkelelfe
    case 6: return {1726, 0, 0, 0, 4028, 0, 0, 0};                   // Vampirin
    }
    return {};
}

// Standardteil der Klasse für einen leeren Platz 0 oder 2 (0x426580).
void class_default(uint32_t cls, uint32_t* slot0, uint32_t* slot2) {
    *slot0 = *slot2 = 0;
    switch (cls) {
    case 1: *slot0 = 4007; break;
    case 2: *slot2 = 4054; break;
    case 3: *slot0 = 3219; break;
    case 6: *slot0 = 4028; break;
    case 8: *slot0 = 3018; break;
    default: break;
    }
}

// Kamera-Basis in der Welt des Originals.
struct Basis {
    Vec3 eye, f, r, u;
    float th, tv;
};
Basis basis() {
    Basis b;
    b.eye = Vec3{0, FigureCamera::kDistance * std::cos(FigureCamera::kPitch),
                 FigureCamera::kDistance * std::sin(FigureCamera::kPitch)};
    b.f = normalize(Vec3{0, 0, 0} - b.eye);
    b.r = Vec3{1, 0, 0};  // X nach rechts
    b.u = cross(b.r, b.f);
    if (b.u.z < 0) b.u = b.u * -1.0f;
    b.th = std::tan(FigureCamera::kAngleDeg * 0.5f * kDeg);
    b.tv = std::tan(FigureCamera::kAngleDeg * 0.75f * 0.5f * kDeg);
    return b;
}

Vec3 rot_z(Vec3 p, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return Vec3{c * p.x - s * p.y, s * p.x + c * p.y, p.z};
}

}  // namespace

std::vector<FigureDef> figures_gold() {
    // VA 0x9E3248, Bildschirmreihenfolge; Werte unverändert (Lage, Drehung, Fenster).
    return {
        fig(2, -100.0f, -82.5f, -59.0f, -30, 35, 320, 120, 320, 3),         // Gladiator
        fig(1, -86.67f, -120.0f, -26.0f, -45, 170, 220, 100, 290, 2),       // Seraphim
        fig(9, -40.0f, -92.5f, -31.0f, 0, 300, 230, 120, 290, 2),           // Dämonin
        fig(8, 6.67f, -110.0f, -31.3f, -45, 465, 330, 125, 200, 13),        // Zwerg
        fig(5, 40.0f, -150.0f, -14.3f, -85, 605, 240, 65, 230, 8),          // Waldelfe
        fig(3, 66.67f, -110.0f, -34.3f, 45, 680, 280, 75, 260, 5),          // Kampfmagier
        fig(4, 100.0f, -140.0f, -20.6f, -45, 760, 250, 90, 220, 22),        // Dunkelelfe
        fig(6, 93.33f, -82.5f, -57.0f, 0, 860, 345, 90, 310, 16),           // Vampirin
    };
}

std::vector<FigureDef> figures_sacred() {
    // Eigene Schätzung: Fußpunkte auf den Oberkanten der sechs Felsen von GUI_CHAR_01..12 (am Bild
    // abgelesen), Tiefe y = -150 + 0,328 (Zeile - 457), aus den Sockeln der Tabelle oben angepasst.
    struct Spot {
        uint32_t cls;
        float sx, sy, turn;
        int slot;
    };
    const Spot spots[] = {{2, 130, 566, -30, 3}, {1, 268, 530, -45, 2}, {5, 437, 508, -85, 8},
                          {3, 590, 510, 45, 5},  {4, 718, 545, -45, 22}, {6, 875, 603, 0, 16}};
    std::vector<FigureDef> out;
    for (const Spot& s : spots) {
        const float depth = -150.0f + 0.328f * (s.sy - 457.0f);
        const Vec3 p = FigureCamera::unproject(s.sx, s.sy, depth);
        out.push_back(fig(s.cls, p.x, p.y, p.z, s.turn, s.sx - 55, s.sy - 290, 110, 285, s.slot));
    }
    return out;
}

uint32_t class_description_number(uint32_t c) {
    switch (c) {
    case 2: return 1060;  // Gladiator
    case 1: return 1061;  // Seraphim
    case 4: return 1062;  // Dunkelelfe
    case 5: return 1063;  // Waldelfe
    case 3: return 1064;  // Kampfmagier
    case 6: return 1065;  // Vampirin
    case 9: return 1066;  // Dämonin
    case 8: return 1067;  // Zwerg
    }
    return 0;
}

const char* class_default_name_key(uint32_t c) {
    switch (c) {
    case 1: return "UI_DEFAULT_SERAPHIM";
    case 2: return "UI_DEFAULT_GLADIATOR";
    case 3: return "UI_DEFAULT_KAMPFMAGIER";
    case 4: return "UI_DEFAULT_DUNKELELF";
    case 5: return "UI_DEFAULT_WALDELFIN";
    case 6: return "UI_DEFAULT_VAMPIRIN";
    case 8: return "UI_DEFAULT_ZWERG";
    case 9: return "UI_DEFAULT_DAEMONIN";
    }
    return "";
}

uint32_t class_intro_sound(uint32_t c) {
    switch (c) {
    case 2: return 17000;
    case 1: return 18120;
    case 4: return 16600;
    case 5: return 17370;
    case 3: return 17750;
    case 6: return 18510;
    case 9: return 21219;
    case 8: return 21545;
    }
    return 0;
}

float FigureCamera::target_aspect() {
    return std::tan(kAngleDeg * 0.5f * kDeg) / std::tan(kAngleDeg * 0.75f * 0.5f * kDeg);
}

void FigureCamera::project(Vec3 p, float* sx, float* sy) {
    const Basis b = basis();
    const Vec3 d = p - b.eye;
    const float z = dot(d, b.f);
    *sx = 512.0f + dot(d, b.r) / z / b.th * 512.0f;
    *sy = 384.0f - dot(d, b.u) / z / b.tv * 384.0f;
}

Vec3 FigureCamera::unproject(float sx, float sy, float depth_y) {
    const Basis b = basis();
    const float nx = (sx - 512.0f) / 512.0f * b.th, ny = (384.0f - sy) / 384.0f * b.tv;
    const Vec3 dir = b.f + b.r * nx + b.u * ny;
    const float t = std::fabs(dir.y) > 1e-6f ? (depth_y - b.eye.y) / dir.y : 0.0f;
    return b.eye + dir * t;
}

HeroFigures::HeroFigures(const ModelPak& models, TextureLookup& textures, const ItemTable& items,
                         std::vector<FigureDef> defs)
    : models_(models), textures_(textures), defs_(std::move(defs)) {
    for (const FigureDef& d : defs_) {
        std::unique_ptr<ModelInstance> inst;
        try {
            const std::string name = d.hero_class < items.size() ? items[d.hero_class].name() : std::string();
            const int entry = name.empty() ? -1 : models_.find(name);
            if (entry < 0) throw std::runtime_error("kein Modell \"" + name + "\"");
            const MdlEntry& e = models_.entry(uint32_t(entry));
            const std::vector<uint8_t> data = models_.read_grn(uint32_t(entry));
            inst = std::make_unique<ModelInstance>(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
            if (d.motion_slot > 0 && size_t(d.motion_slot) < e.slots.size()) {
                const int m = models_.motion_entry(e.slots[size_t(d.motion_slot)]);
                if (m > 0) {
                    const std::vector<uint8_t> md = models_.read_grn(uint32_t(m));
                    inst->set_animation(std::make_shared<GrnFile>(parse_grn(ByteView(md.data(), md.size()))));
                }
            }
            if (items[d.hero_class].texture()) inst->set_texture_image(textures_.get_by_index(items[d.hero_class].texture()));
            log_line("Heldenwahl: Klasse %u Modell %s, Bewegung Platz %d, Textur %u", d.hero_class, name.c_str(), d.motion_slot,
                     items[d.hero_class].texture());
        } catch (const std::exception& ex) {
            log_line("Heldenwahl: Klasse %u: %s", d.hero_class, ex.what());
            inst.reset();
        }
        instances_.push_back(std::move(inst));
    }
    load_pieces(items);
}

void HeroFigures::load_pieces(const ItemTable& items) {
    // Platz je Eintrag der Tabelle nach 0x70C710: 13, 12, 1, keiner, 0, 4, 2, 17.
    static const int kSlotOf[8] = {13, 12, 1, -1, 0, 4, 2, 17};
    pieces_.resize(defs_.size());
    for (size_t k = 0; k < defs_.size(); ++k) {
        if (!instances_[k]) continue;
        const FigureDef& d = defs_[k];
        uint32_t slot_item[20] = {};
        for (int i = 0; i < 8; ++i)
            if (kSlotOf[i] >= 0) slot_item[kSlotOf[i]] = d.items[size_t(i)];
        uint32_t def0 = 0, def2 = 0;
        class_default(d.hero_class, &def0, &def2);
        auto already = [&](uint32_t t) {
            for (uint32_t s : slot_item)
                if (s == t) return true;
            return false;
        };
        if (!slot_item[0] && def0 && !already(def0)) slot_item[0] = def0;
        if (!slot_item[2] && def2 && !already(def2)) slot_item[2] = def2;
        for (int slot = 0; slot < 20; ++slot) {
            const uint32_t type = slot_item[slot];
            if (!type || type >= items.size()) continue;
            const ItemType& it = items[type];
            const std::string name = it.name();
            const int entry = name.empty() ? -1 : models_.find(name);
            if (entry < 0) {
                log_line("Heldenwahl: Klasse %u Teil %u: kein Modell \"%s\"", d.hero_class, type, name.c_str());
                continue;
            }
            try {
                const MdlEntry& e = models_.entry(uint32_t(entry));
                const std::vector<uint8_t> data = models_.read_grn(uint32_t(entry));
                Piece p;
                p.model = std::make_unique<ModelInstance>(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
                p.slot = slot;
                if (it.texture()) p.model->set_texture_image(textures_.get_by_index(it.texture()));
                const bool shield = it.category() == 13;
                if (slot == 13) {
                    p.socket = "Bone_weapon_01";
                    p.host_bones = {"Bone_weapon_01", "Bip01 R Hand"};
                } else if (slot == 12) {
                    p.socket = "Bone_weapon_02";
                    if (shield) p.host_bones = {"Shildbone", "Bip01 L Forearm", "Bip01 L ForeArm"};
                    else p.host_bones = {"Bone_weapon_02", "Bip01 L Hand"};
                } else if (slot == 17) {
                    p.socket = "Bone_spine";
                    p.host_bones = {"Bip01 Spine2"};
                }
                pieces_[k].push_back(std::move(p));
            } catch (const std::exception& ex) {
                log_line("Heldenwahl: Klasse %u Teil %u: %s", d.hero_class, type, ex.what());
            }
        }
        log_line("Heldenwahl: Klasse %u mit %zu Teilen", d.hero_class, pieces_[k].size());
    }
}

HeroFigures::~HeroFigures() = default;

size_t HeroFigures::loaded() const {
    size_t n = 0;
    for (const auto& i : instances_) n += i ? 1 : 0;
    return n;
}

void HeroFigures::update(double seconds) {
    time_ = seconds;
    for (auto& i : instances_)
        if (i) i->update(float(time_));
    for (size_t k = 0; k < pieces_.size() && k < instances_.size(); ++k) {
        const ModelInstance& host = *instances_[k];
        for (Piece& p : pieces_[k]) {
            std::vector<Mat34> w;
            if (p.host_bones.empty()) {
                w = worn_world(p.model->model().skeleton, host.model().skeleton, host.world());
            } else {
                for (const std::string& hb : p.host_bones) {
                    w = hung_world(p.model->model().skeleton, p.model->bind_world(), p.socket, host.model().skeleton,
                                   host.world(), hb);
                    if (!w.empty()) break;
                }
            }
            if (!w.empty()) p.model->pose_from_world(w);
        }
    }
}

void HeroFigures::render(RenderTarget& lit, RenderTarget& dark, const std::vector<bool>& lit_flag) {
    // Die Welt des Originals ist linkshändig (X rechts, Y zur Kamera, Z oben). Der Rasterer der Modelle ist
    // rechtshändig: X wird gespiegelt (X' = -X), dann blickt die Blickrechnung von Camera nach rechts zu -X'.
    // Statt das Modell zu drehen, wird die Kamera in den Modellraum gelegt (gleiches Bild).
    const Basis b = basis();
    const Vec3 eye{0, b.eye.y, b.eye.z};
    for (size_t k = 0; k < defs_.size() && k < instances_.size(); ++k) {
        ModelInstance* inst = instances_[k].get();
        if (!inst) continue;
        const FigureDef& d = defs_[k];
        const Vec3 p{-d.position.x, d.position.y, d.position.z};
        // Modell-+X zeigt bei Drehung 0 zur Kamera (+Y) und dreht mit wachsendem Winkel zur linken
        // Bildschirmseite (+X'): Drehung um Z um 90° - Winkel.
        const float phi = (90.0f - d.turn_deg) * kDeg;
        Camera cam;
        cam.eye = rot_z(eye - p, -phi);
        cam.target = rot_z(Vec3{0, 0, 0} - p, -phi);
        cam.up = Vec3{0, 0, 1};
        cam.fov_y = FigureCamera::kAngleDeg * 0.75f * kDeg;
        cam.near_z = FigureCamera::kNear;
        DrawOptions opt;
        const bool is_lit = k < lit_flag.size() && lit_flag[k];
        inst->draw(is_lit ? lit : dark, cam, textures_, opt);
        if (k < pieces_.size())
            for (const Piece& pc : pieces_[k]) pc.model->draw(is_lit ? lit : dark, cam, textures_, opt);
    }
}

}  // namespace sacred
