#include "model/equipment.h"

#include <cmath>

namespace sacred {
namespace {

bool same_name(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    // ASCII only, as tolower of the C locale: bone names are looked up for every worn part of every frame.
    const auto low = [](char ch) { return ch >= 'A' && ch <= 'Z' ? char(ch + ('a' - 'A')) : ch; };
    for (size_t i = 0; i < a.size(); ++i)
        if (low(a[i]) != low(b[i])) return false;
    return true;
}

}  // namespace

int find_bone(const std::vector<GrnBone>& skeleton, const std::string& name) {
    for (size_t i = 0; i < skeleton.size(); ++i)
        if (same_name(skeleton[i].name, name)) return int(i);
    return -1;
}

Mat34 strip_scale(const Mat34& m) {
    Mat34 r = m;
    for (int c = 0; c < 3; ++c) {
        const float len = std::sqrt(m.m[c] * m.m[c] + m.m[4 + c] * m.m[4 + c] + m.m[8 + c] * m.m[8 + c]);
        if (len < 1e-8f) continue;
        for (int row = 0; row < 3; ++row) r.m[row * 4 + c] = m.m[row * 4 + c] / len;
    }
    return r;
}

std::vector<Mat34> worn_world(const std::vector<GrnBone>& item_skeleton, const std::vector<GrnBone>& host_skeleton,
                              const std::vector<Mat34>& host_world) {
    std::vector<Mat34> out(item_skeleton.size());
    for (size_t i = 0; i < item_skeleton.size(); ++i) {
        const int h = find_bone(host_skeleton, item_skeleton[i].name);
        if (h >= 0 && size_t(h) < host_world.size()) {
            out[i] = host_world[size_t(h)];
        } else {
            const uint32_t p = item_skeleton[i].parent;
            out[i] = (p < i) ? out[p] : (host_world.empty() ? Mat34{} : host_world[0]);
        }
    }
    return out;
}

std::vector<Mat34> hung_world(const std::vector<GrnBone>& item_skeleton, const std::vector<Mat34>& item_bind,
                              const std::string& socket, const std::vector<GrnBone>& host_skeleton,
                              const std::vector<Mat34>& host_world, const std::string& host_bone) {
    const int hb = find_bone(host_skeleton, host_bone);
    if (hb < 0 || size_t(hb) >= host_world.size()) return {};
    int sb = socket.empty() ? -1 : find_bone(item_skeleton, socket);
    if (sb < 0) sb = 0;  // Teil ohne Steckdose: an der Wurzel gehalten
    const Mat34 attach = strip_scale(host_world[size_t(hb)]) * inverse(strip_scale(item_bind[size_t(sb)]));
    std::vector<Mat34> out(item_bind.size());
    for (size_t i = 0; i < item_bind.size(); ++i) out[i] = attach * item_bind[i];
    return out;
}

}  // namespace sacred
