#include "scene/actor_models.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <vector>

namespace sacred::scene {
namespace {

std::string key_of(const std::string& name) {
    std::string k = name;
    for (char& c : k) c = char(std::toupper(static_cast<unsigned char>(c)));
    if (k.size() > 4 && k.compare(k.size() - 4, 4, ".GRN") == 0) k.resize(k.size() - 4);
    return k;
}

size_t estimate_bytes(const GrnFile& g, size_t file_bytes) {
    size_t n = file_bytes;
    for (const GrnMesh& m : g.meshes) n += m.positions.size() * (sizeof(Vec3) * 2 + sizeof(Mat34));
    return n;
}

// Reihen der Bewegungsplätze (Kopf von actor_models.h).
const int kStand[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
const int kWalk[] = {27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42};
const int kRun[] = {40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 27, 28, 29};
const int kActivate[] = {170};
const int kDeactivate[] = {171};

}  // namespace

ActorModels::ActorModels(const ModelPak& pak, size_t budget_bytes) : pak_(pak), budget_(budget_bytes) {}

void ActorModels::begin_frame(double now) {
    loads_this_frame_ = 0;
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
            if (std::shared_ptr<const GrnFile> p = it->second.lock()) return p;
        const std::vector<uint8_t> data = pak_.read_grn(uint32_t(m));
        if (data.empty()) continue;
        auto g = std::make_shared<GrnFile>(parse_grn(ByteView(data.data(), data.size())));
        motions_[m] = g;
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
        am.bytes = estimate_bytes(g, grn.size());
        am.model = std::make_unique<SceneModel>(std::move(g), e.scale[0]);
        am.model->world_depth = true;
        am.stand = motion(e, kStand, int(sizeof(kStand) / sizeof(int)));
        am.walk = motion(e, kWalk, int(sizeof(kWalk) / sizeof(int)));
        am.run = motion(e, kRun, int(sizeof(kRun) / sizeof(int)));
        am.activate = motion(e, kActivate, 1);
        am.deactivate = motion(e, kDeactivate, 1);
        for (const auto* m : {&am.stand, &am.walk, &am.run})
            if (*m) am.bytes += size_t((*m)->animation.tracks.size()) * 4096;  // grobe Schätzung je Spur
    } catch (const std::exception&) {
        am.model.reset();
        am.failed = true;
        ++stats_.failures;
        return nullptr;
    }
    ++stats_.loads;
    stats_.bytes += am.bytes;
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

void ActorModels::trim(double now) {
    if (stats_.bytes <= budget_) return;
    std::vector<std::pair<double, std::string>> order;
    for (auto& kv : models_)
        if (!kv.second.failed && now - kv.second.used > 5.0) order.emplace_back(kv.second.used, kv.first);
    std::sort(order.begin(), order.end());
    for (const auto& o : order) {
        if (stats_.bytes <= budget_ * 3 / 4) break;
        auto it = models_.find(o.second);
        stats_.bytes -= (std::min)(stats_.bytes, it->second.bytes);
        models_.erase(it);
        ++stats_.evictions;
    }
    stats_.resident = models_.size();
}

}  // namespace sacred::scene
