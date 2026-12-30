#include "scene/actor_models.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iterator>
#include <vector>

#include "model/equipment.h"
#include "model/outfit.h"
#include "rules/item_rules.h"

namespace sacred::scene {
namespace {

std::string key_of(const std::string& name) {
    std::string k = name;
    for (char& c : k) c = char(std::toupper(static_cast<unsigned char>(c)));
    if (k.size() > 4 && k.compare(k.size() - 4, 4, ".GRN") == 0) k.resize(k.size() - 4);
    return k;
}

// The parsed file, the posed copy of its points and the corners a draw puts together.
size_t resident_bytes(const GrnFile& g) {
    size_t n = memory_bytes(g);
    for (const GrnMesh& m : g.meshes) n += m.positions.size() * (sizeof(Vec3) + sizeof(Mat34));
    for (const GrnPass& p : g.passes) n += p.triangles.size() * 3 * sizeof(Vertex);
    return n;
}

// Reihen der Bewegungsplätze (Kopf von actor_models.h).
const int kStand[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
const int kWalk[] = {27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42};
const int kRun[] = {40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 27, 28, 29};
const int kActivate[] = {170};
const int kDeactivate[] = {171};

// Erster Angriffsplatz der Waffenklasse (Tabelle 0x956F80 der Exe: 79 + 5c, Klasse 13: 241, 14 wie 12).
int attack_base(int weapon_class) {
    const int c = weapon_class == 14 ? 12 : weapon_class;
    if (c == 13) return 241;
    return 79 + 5 * (c < 0 || c > 13 ? 0 : c);
}

}  // namespace

ActorModels::ActorModels(const ModelPak& pak, size_t budget_bytes) : pak_(pak), budget_(budget_bytes) {}

void ActorModels::begin_frame(double now) {
    loads_this_frame_ = 0;
    now_ = now;
    trim(now);
}

bool ActorModels::has(const std::string& name) const {
    auto it = models_.find(key_of(name));
    return it != models_.end() && !it->second.failed;
}

std::shared_ptr<const GrnFile> ActorModels::motion(const MdlEntry& e, const int* slots, int n) {
    for (int i = 0; i < n; ++i) {
        const int s = slots[i];
        if (size_t(s) >= e.slots.size() || e.slots[size_t(s)] == 0) continue;
        const int m = pak_.motion_entry(e.slots[size_t(s)]);
        if (m <= 0) continue;
        auto it = motions_.find(m);
        if (it != motions_.end())
            if (std::shared_ptr<const GrnFile> p = it->second.file.lock()) return p;
        const std::vector<uint8_t> data = pak_.read_grn(uint32_t(m));
        if (data.empty()) continue;
        auto g = std::make_shared<GrnFile>(parse_grn(ByteView(data.data(), data.size())));
        motions_[m] = SharedMotion{g, memory_bytes(*g)};
        return g;
    }
    return nullptr;
}

ActorModel* ActorModels::load(const std::string& key, const std::string& name, double now) {
    const auto t0 = std::chrono::steady_clock::now();
    ActorModel& am = models_[key];
    am.used = now;
    const int mi = pak_.find(name);
    if (mi < 0) {
        am.failed = true;
        ++stats_.failures;
        return nullptr;
    }
    try {
        const MdlEntry& e = pak_.entry(uint32_t(mi));
        const std::vector<uint8_t> grn = pak_.read_grn(uint32_t(mi));
        GrnFile g = parse_grn(ByteView(grn.data(), grn.size()));
        am.bytes = resident_bytes(g);
        am.model = std::make_unique<SceneModel>(std::move(g), e.scale[0]);
        am.model->world_depth = true;
        am.entry = mi;
        am.stand = motion(e, kStand, int(sizeof(kStand) / sizeof(int)));
        am.walk = motion(e, kWalk, int(sizeof(kWalk) / sizeof(int)));
        am.run = motion(e, kRun, int(sizeof(kRun) / sizeof(int)));
        am.activate = motion(e, kActivate, 1);
        am.deactivate = motion(e, kDeactivate, 1);
    } catch (const std::exception&) {
        am.model.reset();
        am.failed = true;
        ++stats_.failures;
        return nullptr;
    }
    ++stats_.loads;
    model_bytes_ += am.bytes;
    stats_.bytes = model_bytes_ + live_motion_bytes();
    stats_.resident = models_.size();
    stats_.load_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return &am;
}

ActorModel* ActorModels::get(const std::string& name, double now) {
    if (name.empty()) return nullptr;
    const std::string key = key_of(name);
    auto it = models_.find(key);
    if (it != models_.end()) {
        it->second.used = now;
        return it->second.failed ? nullptr : &it->second;
    }
    if (loads_this_frame_ >= load_per_frame_) {
        ++stats_.deferred;
        return nullptr;
    }
    ++loads_this_frame_;
    return load(key, name, now);
}

bool ActorModels::preload(const std::string& name, double now) {
    if (name.empty()) return false;
    const std::string key = key_of(name);
    auto it = models_.find(key);
    if (it != models_.end()) return !it->second.failed;
    return load(key, name, now) != nullptr;
}

size_t ActorModels::live_motion_bytes() {
    size_t n = 0;
    for (auto it = motions_.begin(); it != motions_.end();) {
        const bool gone = it->second.file.expired();
        if (!gone) n += it->second.bytes;
        it = gone ? motions_.erase(it) : std::next(it);
    }
    return n;
}

void ActorModels::trim(double now) {
    stats_.bytes = model_bytes_ + live_motion_bytes();
    if (stats_.bytes <= budget_) return;
    // First the poses of the bone lookups: they hold motions too, else those of evicted models stay.
    for (auto it = slot_poses_.begin(); it != slot_poses_.end();)
        it = now - it->second.used > 5.0 ? slot_poses_.erase(it) : std::next(it);
    std::vector<std::pair<double, std::string>> order;
    for (auto& kv : models_)
        if (!kv.second.failed && now - kv.second.used > 5.0) order.emplace_back(kv.second.used, kv.first);
    std::sort(order.begin(), order.end());
    for (const auto& o : order) {
        stats_.bytes = model_bytes_ + live_motion_bytes();
        if (stats_.bytes <= budget_ * 3 / 4) break;
        const auto it = models_.find(o.second);
        model_bytes_ -= it->second.bytes;
        models_.erase(it);
        ++stats_.evictions;
    }
    stats_.bytes = model_bytes_ + live_motion_bytes();
    stats_.resident = models_.size();
}

game::FightMotion fight_kind(const game::FightPose& pose) {
    using A = game::FightPose::Action;
    switch (pose.action) {
        case A::Attack:
            return game::FightMotion::Attack;
        case A::Hit:
            return game::FightMotion::Hit;
        case A::Dying:
        case A::Dead:
            return game::FightMotion::Death;
        case A::Art:
            return pose.variant ? game::FightMotion::Slot : game::FightMotion::Attack;
        case A::None:
        case A::Stance:
            break;
    }
    return game::FightMotion::Stance;
}

int ActorModels::body_slot(const std::string& model, const game::FightPose& pose, game::Gait gait) const {
    const int entry = pak_.find(model);
    if (entry < 0) return -1;
    const MdlEntry& e = pak_.entry(uint32_t(entry));
    const int c = pose.weapon_class;
    if (pose.action != game::FightPose::Action::None) return fight_slot(e, fight_kind(pose), c, pose.variant);
    if (gait == game::Gait::Run) return fight_slot(e, game::FightMotion::Run, c, 0);
    if (gait == game::Gait::Walk) return fight_slot(e, game::FightMotion::Walk, c, 0);
    const int own = c == 14 ? 13 : 1 + c;
    if (own > 0 && own <= 13 && size_t(own) < e.slots.size() && e.slots[size_t(own)] != 0) return own;
    for (const int slot : kStand)
        if (size_t(slot) < e.slots.size() && e.slots[size_t(slot)] != 0) return slot;
    return -1;
}

int ActorModels::fight_slot(const MdlEntry& e, game::FightMotion kind, int weapon_class, int variant) const {
    auto has = [&](int slot) { return slot > 0 && size_t(slot) < e.slots.size() && e.slots[size_t(slot)] != 0; };
    int c = weapon_class == 14 ? 12 : weapon_class;
    if (c < 0 || c > 13) c = 0;
    switch (kind) {
        case game::FightMotion::Stance: {
            const int s = c == 13 ? 236 : 14 + c;
            if (has(s)) return s;
            return has(14) ? 14 : -1;
        }
        case game::FightMotion::Attack: {
            const int s = attack_base(weapon_class);
            if (variant > 0 && variant < 5 && has(s + variant)) return s + variant;
            for (int t : {s, 89, 84, 79})
                if (has(t)) return t;
            return -1;
        }
        case game::FightMotion::Hit:
            return has(175) ? 175 : -1;
        case game::FightMotion::Death:
            if (has(variant)) return variant;
            if (variant == 228) return -1;  // 228 nur, wenn das Modell sie hat
            for (int t : {174, 173})
                if (has(t)) return t;
            return -1;
        case game::FightMotion::Slot:
            // Platz einer Kampfkunst; ein fehlender Zauberplatz ist die 154 (0x522030), sonst ein Angriffsschlag.
            if (has(variant)) return variant;
            if (variant >= 155 && variant <= 164 && has(154)) return 154;
            for (int t : {attack_base(weapon_class), 89, 84, 79})
                if (has(t)) return t;
            return -1;
        case game::FightMotion::Run:
            if (has(40 + c)) return 40 + c;
            for (int t : kRun)
                if (has(t)) return t;
            return -1;
        case game::FightMotion::Walk:
            if (has(27 + c)) return 27 + c;
            for (int t : kWalk)
                if (has(t)) return t;
            return -1;
    }
    return -1;
}

std::shared_ptr<const GrnFile> ActorModels::gait_motion(ActorModel& am, game::Gait gait, int weapon_class) {
    if (am.entry < 0) return nullptr;
    const MdlEntry& e = pak_.entry(uint32_t(am.entry));
    int c = weapon_class == 14 ? 12 : weapon_class;
    if (c < 0 || c > 12) c = 0;
    const int base = gait == game::Gait::Run ? 40 : (gait == game::Gait::Walk ? 27 : 1);
    const int slot = base + c;
    auto it = am.fight.find(slot);
    if (it != am.fight.end() && it->second) return it->second;
    if (size_t(slot) < e.slots.size() && e.slots[size_t(slot)] != 0) {
        const int one[] = {slot};
        std::shared_ptr<const GrnFile> m = motion(e, one, 1);
        am.fight[slot] = m;
        if (m) return m;
    }
    if (gait == game::Gait::Run) return am.run ? am.run : am.walk;
    if (gait == game::Gait::Walk) return am.walk ? am.walk : am.run;
    return am.stand;
}

std::shared_ptr<const GrnFile> ActorModels::flight_motion(ActorModel& am, game::Gait gait, int weapon_class) {
    const int slot = (gait == game::Gait::Stand ? 145 : 148) + (weapon_class == 2 ? 1 : 0);
    if (std::shared_ptr<const GrnFile> m = slot_motion(am, slot)) return m;
    return gait_motion(am, gait, weapon_class);
}

std::shared_ptr<const GrnFile> ActorModels::fight_motion(ActorModel& am, game::FightMotion kind, int weapon_class,
                                                         int variant) {
    if (am.entry < 0) return nullptr;
    const MdlEntry& e = pak_.entry(uint32_t(am.entry));
    const int slot = fight_slot(e, kind, weapon_class, variant);
    if (slot < 0) return nullptr;
    auto it = am.fight.find(slot);
    if (it != am.fight.end()) return it->second;
    const int one[] = {slot};
    std::shared_ptr<const GrnFile> m = motion(e, one, 1);
    am.fight[slot] = m;
    return m;
}

std::shared_ptr<const GrnFile> ActorModels::slot_motion(ActorModel& am, int slot) {
    if (am.entry < 0 || slot <= 0) return nullptr;
    auto it = am.fight.find(slot);
    if (it != am.fight.end()) return it->second;
    const int one[] = {slot};
    std::shared_ptr<const GrnFile> m = motion(pak_.entry(uint32_t(am.entry)), one, 1);
    am.fight[slot] = m;
    return m;
}

double ActorModels::slot_duration(const std::string& model, int slot) {
    const int mi = pak_.find(model);
    if (mi < 0 || slot <= 0) return 0;
    const int one[] = {slot};
    try {
        const std::shared_ptr<const GrnFile> m = motion(pak_.entry(uint32_t(mi)), one, 1);
        return m ? double(m->animation.duration) : 0.0;
    } catch (const std::exception&) {
        return 0;
    }
}

game::MotionTiming ActorModels::fight_timing(const std::string& model, game::FightMotion kind, int weapon_class,
                                             int variant) {
    const std::string key = key_of(model) + "/" + std::to_string(int(kind)) + "/" + std::to_string(weapon_class) + "/" +
                            std::to_string(variant);
    auto it = timings_.find(key);
    if (it != timings_.end()) return it->second;
    game::MotionTiming t;
    const int mi = pak_.find(model);
    if (mi >= 0) {
        const MdlEntry& e = pak_.entry(uint32_t(mi));
        const int slot = fight_slot(e, kind, weapon_class, variant);
        if (slot >= 0) {
            const uint32_t ordinal = e.slots[size_t(slot)];
            const int one[] = {slot};
            try {
                std::shared_ptr<const GrnFile> m = motion(e, one, 1);
                if (m && m->animation.duration > 0.01f) {
                    t.valid = true;
                    t.duration = m->animation.duration;
                }
            } catch (const std::exception&) {
                t.valid = false;
            }
            // Zeitpunkte (OpenSacred docs/02 §4.1, fight.md "Melee"): MotionDesc +0x80/+0x84 Fußzeitpunkte, +0x9C
            // Eigenfaktor, +0xA0 erster Trefferzeitpunkt als Anteil (0 heißt 0,5), +0xA4 zweiter. In models.pak
            // sind diese Felder bei den Angriffen leer; die Werte stehen in MOTIONS.PAK, Satz = Ordinalzahl
            // (belegt: Satzfeld +0x00 = Ordinalzahl bei allen Sätzen, Test combat_motions). Ohne Tabelle die
            // MotionDesc.
            float d[10] = {};
            if (motion_table_ && ordinal < motion_table_->size()) {
                const MotionParams& p = (*motion_table_)[ordinal];
                d[0] = p.floats_46[0];
                d[1] = p.floats_46[1];
                for (int i = 0; i < 3; ++i) d[7 + i] = p.floats_62[i];
            } else if (pak_.motion_entry(ordinal) > 0) {
                pak_.pak().read(uint64_t(pak_.entry(uint32_t(pak_.motion_entry(ordinal))).offset) + 0x80, d, sizeof(d));
            }
            if (kind == game::FightMotion::Attack) {
                // Varianten: die belegten Plätze ab dem ersten der Klasse am Stück, höchstens fünf (0x546B22).
                const size_t base = size_t(attack_base(weapon_class));
                int n = 0;
                while (n < 5 && base + size_t(n) < e.slots.size() && e.slots[base + size_t(n)] != 0) ++n;
                t.variants = (std::max)(1, n);
            }
            t.feet[0] = d[0];
            t.feet[1] = d[1];
            t.speed = d[7] > 0 ? d[7] : 1.0f;
            t.hit = d[8] > 0 ? d[8] : 0.5f;
            t.hit2 = d[9] > 0 ? d[9] : 0.0f;
            // Die Reihe aller Trefferzeitpunkte (nur MOTIONS.PAK): die Attacke liest den n-ten bis zum ersten
            // ohne Wert (0x4135D0).
            if (motion_table_ && ordinal < motion_table_->size())
                for (int i = 0; i < 8; ++i) {
                    const float p = (*motion_table_)[ordinal].floats_62[1 + i];
                    if (!(p > 0 && p <= 1.0f)) break;
                    t.points[t.n_points++] = p;
                }
        }
    }
    timings_[key] = t;
    return t;
}

ActorModels::SlotPose ActorModels::load_slot_pose(const std::string& model, int slot) {
    SlotPose p;
    const int mi = pak_.find(model);
    if (mi < 0) return p;
    try {
        const MdlEntry& e = pak_.entry(uint32_t(mi));
        const std::shared_ptr<const GrnFile> m = motion(e, &slot, 1);
        if (!m) return p;
        const std::vector<uint8_t> grn = pak_.read_grn(uint32_t(mi));
        p.skeleton = parse_grn(ByteView(grn.data(), grn.size())).skeleton;
        p.binding = bind_animation(p.skeleton, *m);
        p.scale = e.scale[0];
        p.motion = m;
    } catch (const std::exception&) {
        p.motion = nullptr;
    }
    return p;
}

const ActorModels::SlotPose& ActorModels::slot_pose(const std::string& model, int slot) {
    const std::string key = key_of(model) + "/" + std::to_string(slot);
    auto it = slot_poses_.find(key);
    if (it == slot_poses_.end()) it = slot_poses_.emplace(key, load_slot_pose(model, slot)).first;
    it->second.used = now_;
    return it->second;
}

std::optional<Vec3> ActorModels::bone_at(const std::string& model, int slot, const char* bone, double seconds) {
    const std::optional<Mat34> m = bone_matrix(model, slot, bone, seconds);
    if (!m) return std::nullopt;
    return Vec3{m->m[3], m->m[7], m->m[11]};
}

std::optional<Mat34> ActorModels::bone_matrix(const std::string& model, int slot, const char* bone, double seconds) {
    const SlotPose& p = slot_pose(model, slot);
    const int b = p.motion ? find_bone(p.skeleton, bone) : -1;
    if (b < 0) return std::nullopt;
    std::vector<Mat34> world;
    pose_world(p.skeleton, &p.motion->animation, &p.binding, float(seconds), p.scale, world);
    return world[size_t(b)];
}

const ActorModels::Rig& ActorModels::rig_of(const std::string& item_model) {
    auto it = rigs_.find(item_model);
    if (it != rigs_.end()) return it->second;
    Rig r;
    const int mi = pak_.find(item_model);
    if (mi >= 0) try {
            const std::vector<uint8_t> grn = pak_.read_grn(uint32_t(mi));
            r.skeleton = parse_grn(ByteView(grn.data(), grn.size())).skeleton;
            pose_world(r.skeleton, nullptr, nullptr, 0, pak_.entry(uint32_t(mi)).scale[0], r.bind);
        } catch (const std::exception&) {
            r = Rig();
        }
    return rigs_.emplace(item_model, std::move(r)).first->second;
}

std::optional<Vec3> ActorModels::held_bone_at(const Posed& body_at, const char* bone, const HeldItem& held) {
    const Rig& rig = rig_of(held.model);
    const int b = find_bone(rig.skeleton, bone);
    if (b < 0) return std::nullopt;
    const SlotPose& p = slot_pose(body_at.model, body_at.slot);
    if (!p.motion) return std::nullopt;
    std::vector<Mat34> body;
    pose_world(p.skeleton, &p.motion->animation, &p.binding, float(body_at.seconds), p.scale, body);
    const std::vector<Mat34> world =
        mounted_world(mounting_for(held.hand, held.item, rules::cat::Weapon), rig.skeleton, rig.bind, p.skeleton, body);
    if (size_t(b) >= world.size()) return std::nullopt;
    const Mat34& m = world[size_t(b)];
    return Vec3{m.m[3], m.m[7], m.m[11]};
}

game::BoneLookup fight_bone_lookup(ActorModels& models, game::ActorTypes& types) {
    return [m = &models, t = &types](int32_t type, int slot, const char* bone, double seconds, uint32_t item,
                                     int hand) -> std::optional<Vec3> {
        if (!item) return m->bone_at(t->get(type).model, slot, bone, seconds);
        return m->held_bone_at({t->get(type).model, slot, seconds}, bone, {t->get(int32_t(item)).model, item, hand});
    };
}

game::MotionLookup fight_motion_lookup(ActorModels& models, game::ActorTypes& types) {
    ActorModels* m = &models;
    game::ActorTypes* t = &types;
    return [m, t](int32_t type, game::FightMotion kind, int weapon_class, int variant) {
        return m->fight_timing(t->get(type).model, kind, weapon_class, variant);
    };
}

}  // namespace sacred::scene
