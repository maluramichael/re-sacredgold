#include "ui/hero_figures.h"

#include <cmath>
#include <exception>

#include "core/log.h"
#include "gamedata/items.h"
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
        case 2:
            return {1726, 0, 4054, 0, 0, 0, 0, 0};  // Gladiator
        case 1:
            return {4008, 0, 4004, 4002, 4007, 4001, 4005, 4006};  // Seraphim
        case 9:
            return {1242, 1246, 1220, 1224, 1222, 1221, 1219, 0};  // Dämonin
        case 8:
            return {1853, 0, 3009, 3010, 3012, 3011, 3008, 0};  // Zwerg
        case 5:
            return {0, 1743, 0, 0, 0, 0, 0, 0};  // Waldelfe
        case 3:
            return {1716, 0, 0, 0, 3219, 0, 0, 0};  // Kampfmagier
        case 4:
            return {1865, 1862, 0, 0, 0, 0, 0, 0};  // Dunkelelfe
        case 6:
            return {1726, 0, 0, 0, 4028, 0, 0, 0};  // Vampirin
        default:
            break;
    }
    return {};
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
        fig(2, -100.0f, -82.5f, -59.0f, -30, 35, 320, 120, 320, 3),    // Gladiator
        fig(1, -86.67f, -120.0f, -26.0f, -45, 170, 220, 100, 290, 2),  // Seraphim
        fig(9, -40.0f, -92.5f, -31.0f, 0, 300, 230, 120, 290, 2),      // Dämonin
        fig(8, 6.67f, -110.0f, -31.3f, -45, 465, 330, 125, 200, 13),   // Zwerg
        fig(5, 40.0f, -150.0f, -14.3f, -85, 605, 240, 65, 230, 8),     // Waldelfe
        fig(3, 66.67f, -110.0f, -34.3f, 45, 680, 280, 75, 260, 5),     // Kampfmagier
        fig(4, 100.0f, -140.0f, -20.6f, -45, 760, 250, 90, 220, 22),   // Dunkelelfe
        fig(6, 93.33f, -82.5f, -57.0f, 0, 860, 345, 90, 310, 16),      // Vampirin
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
    const Spot spots[] = {{2, 130, 566, -30, 3}, {1, 268, 530, -45, 2},  {5, 437, 508, -85, 8},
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
        case 2:
            return 1060;  // Gladiator
        case 1:
            return 1061;  // Seraphim
        case 4:
            return 1062;  // Dunkelelfe
        case 5:
            return 1063;  // Waldelfe
        case 3:
            return 1064;  // Kampfmagier
        case 6:
            return 1065;  // Vampirin
        case 9:
            return 1066;  // Dämonin
        case 8:
            return 1067;  // Zwerg
        default:
            break;
    }
    return 0;
}

const char* class_default_name_key(uint32_t c) {
    switch (c) {
        case 1:
            return "UI_DEFAULT_SERAPHIM";
        case 2:
            return "UI_DEFAULT_GLADIATOR";
        case 3:
            return "UI_DEFAULT_KAMPFMAGIER";
        case 4:
            return "UI_DEFAULT_DUNKELELF";
        case 5:
            return "UI_DEFAULT_WALDELFIN";
        case 6:
            return "UI_DEFAULT_VAMPIRIN";
        case 8:
            return "UI_DEFAULT_ZWERG";
        case 9:
            return "UI_DEFAULT_DAEMONIN";
        default:
            break;
    }
    return "";
}

uint32_t class_intro_sound(uint32_t c) {
    switch (c) {
        case 2:
            return 17000;
        case 1:
            return 18120;
        case 4:
            return 16600;
        case 5:
            return 17370;
        case 3:
            return 17750;
        case 6:
            return 18510;
        case 9:
            return 21219;
        case 8:
            return 21545;
        default:
            break;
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
            int loaded_slot = 0;
            for (const int slot : {d.motion_slot, d.motion_fallback}) {
                if (slot <= 0 || size_t(slot) >= e.slots.size()) continue;
                const int m = models_.motion_entry(e.slots[size_t(slot)]);
                if (m <= 0) continue;
                const std::vector<uint8_t> md = models_.read_grn(uint32_t(m));
                inst->set_animation(std::make_shared<GrnFile>(parse_grn(ByteView(md.data(), md.size()))));
                loaded_slot = slot;
                break;
            }
            if (items[d.hero_class].texture()) inst->set_texture_image(hold(items[d.hero_class].texture()));
            log_line("Heldenwahl: Klasse %u Modell %s, Bewegung Platz %d, Textur %u", d.hero_class, name.c_str(),
                     loaded_slot, items[d.hero_class].texture());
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
        OutfitSlots slots = d.outfit;
        if (!d.full_outfit) {
            slots = {};
            for (int i = 0; i < 8; ++i)
                if (kSlotOf[i] >= 0) slots[size_t(kSlotOf[i])] = d.items[size_t(i)];
        }
        for (const OutfitPiece& o : hero_outfit(items, d.hero_class, slots)) {
            const int entry = models_.find(o.model);
            if (entry < 0) {
                log_line("Heldenwahl: Klasse %u Teil %u: kein Modell \"%s\"", d.hero_class, o.type, o.model.c_str());
                continue;
            }
            try {
                const MdlEntry& e = models_.entry(uint32_t(entry));
                const std::vector<uint8_t> data = models_.read_grn(uint32_t(entry));
                Piece p;
                p.model = std::make_unique<ModelInstance>(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
                p.mount = o.mount;
                p.effect = o.effect;
                if (o.texture) p.model->set_texture_override(hold(o.texture));
                pieces_[k].push_back(std::move(p));
            } catch (const std::exception& ex) {
                log_line("Heldenwahl: Klasse %u Teil %u: %s", d.hero_class, o.type, ex.what());
            }
        }
        log_line("Heldenwahl: Klasse %u mit %zu Teilen", d.hero_class, pieces_[k].size());
    }
}

HeroFigures::~HeroFigures() = default;

bool HeroFigures::warm() const {
    return warm_ && warm_evictions_ == textures_.evictions();
}

const Image* HeroFigures::hold(uint32_t texture) {
    held_.push_back(textures_.share_by_index(texture));
    return held_.back().get();
}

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
            const std::vector<Mat34> w = mounted_world(p.mount, p.model->model().skeleton, p.model->bind_world(),
                                                       host.model().skeleton, host.world());
            if (!w.empty()) p.model->pose_from_world(w);
            if (effect_layer(textures_, p.effect, effect_clock(time_), p.layer)) p.model->set_effect_layer(&p.layer);
        }
    }
}

// Licht der Figuren (Karte 3432, an der Exe): zwei Richtungslichter, die 0x6F1250 je Figur anlegt, Material-
// Streulicht 1 und -Umgebung 0,7 (0x642910). Licht A brennt immer (Gegenlicht von oben, hinten, rechts) und hat als
// einziges Umgebungsanteil (0,1 mal seine Farbe); Licht B (von oben vorn) schaltet 0x6F1B30 nur für die Figur unter
// der Maus und die gewählte zu (0x642FD0 mit Faktor 1 oder 0). Eine Tönung gibt es nicht.
static DrawOptions figure_light(bool lit) {
    const Vec3 a{0.60f, 0.90f, 1.0f}, b{0.65f, 0.80f, 1.0f};
    DrawOptions opt;
    opt.ambient = a * 0.07f;
    opt.lights[0] = {{0.408f, 0.790f, -0.456f}, a};
    opt.lights[1] = {{0.0f, 0.748f, 0.664f}, lit ? b : Vec3{}};
    return opt;
}

void HeroFigures::render(RenderTarget& rt, const std::vector<bool>& lit_flag, int row_start, int row_step) {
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
        DrawOptions opt = figure_light(k < lit_flag.size() && lit_flag[k]);
        opt.row_start = row_start;
        opt.row_step = row_step;
        inst->draw(rt, cam, textures_, opt);
        if (k < pieces_.size())
            for (const Piece& pc : pieces_[k]) pc.model->draw(rt, cam, textures_, opt);
    }
    if (row_step == 1) warm_ = true, warm_evictions_ = textures_.evictions();
}

}  // namespace sacred
