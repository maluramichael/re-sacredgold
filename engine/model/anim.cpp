#include "model/anim.h"

#include <algorithm>
#include <map>

namespace sacred {

namespace {

// Index j mit times[j] <= t < times[j + 1], geklemmt auf 0 .. n - 2.
size_t span_index(const std::vector<float>& times, float t) {
    const size_t n = times.size();
    if (n < 2 || t <= times[0]) return 0;
    if (t >= times[n - 1]) return n - 2;
    const auto it = std::upper_bound(times.begin(), times.end(), t);
    return size_t(it - times.begin()) - 1;
}

}  // namespace

bool sample_curve(const GrnCurve& c, float t, float* out) {
    const size_t n = c.keys(), s = c.stride;
    if (n == 0 || c.values.size() < n * s) return false;
    const float* v = c.values.data();
    if (n == 1) {
        std::copy(v, v + s, out);
        return true;
    }
    t = std::clamp(t, c.times.front(), c.times.back());
    const size_t j = span_index(c.times, t);
    if (c.mode == 0) {
        const size_t k = t >= c.times[j + 1] ? j + 1 : j;
        std::copy(v + k * s, v + k * s + s, out);
        return true;
    }
    if (c.mode == 1) {
        const float t0 = c.times[j], t1 = c.times[j + 1];
        const float f = t1 > t0 ? (t - t0) / (t1 - t0) : 0.0f;
        if (s == 4) {
            // Kürzerer Weg: zweiten Schlüssel in die Halbkugel des ersten.
            const float* a = v + j * 4;
            const float* b = v + (j + 1) * 4;
            const float sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1.0f : 1.0f;
            for (size_t k = 0; k < 4; ++k) out[k] = a[k] * (1 - f) + b[k] * sign * f;
        } else {
            for (size_t k = 0; k < s; ++k) out[k] = v[j * s + k] * (1 - f) + v[(j + 1) * s + k] * f;
        }
        return true;
    }
    // Art 2 (und unbekannte, Art 3 kommt nicht vor): quadratischer B-Spline mit Kontrollpunkten.
    const size_t jm = j == 0 ? 0 : j - 1, jp = j + 1, jpp = std::min(j + 2, n - 1);
    const float ta = c.times[jm], tb = c.times[j], tc = c.times[jp], td = c.times[jpp];
    const float f1 = tc > tb ? (t - tb) / (tc - tb) : 0.0f;
    const float f2 = tc > ta ? (t - ta) / (tc - ta) : 0.0f;
    const float g = f1 + f2 - f1 * f2;
    const float h = td > tb ? f1 * (t - tb) / (td - tb) : 0.0f;
    const float w0 = 1 - g, w1 = g - h, w2 = h;
    const float* a = v + jm * s;
    const float* b = v + j * s;
    const float* d = v + jp * s;
    if (s == 4) {
        const float sa = a[0] * d[0] + a[1] * d[1] + a[2] * d[2] + a[3] * d[3] < 0 ? -1.0f : 1.0f;
        const float sb = b[0] * d[0] + b[1] * d[1] + b[2] * d[2] + b[3] * d[3] < 0 ? -1.0f : 1.0f;
        for (size_t k = 0; k < 4; ++k) out[k] = a[k] * sa * w0 + b[k] * sb * w1 + d[k] * w2;
    } else {
        for (size_t k = 0; k < s; ++k) out[k] = a[k] * w0 + b[k] * w1 + d[k] * w2;
    }
    return true;
}

BoneTransform sample_track(const GrnTrack& track, float t, const BoneTransform& fallback) {
    BoneTransform r = fallback;
    float tmp[9];
    if (sample_curve(track.translation, t, tmp)) r.translation = {tmp[0], tmp[1], tmp[2]};
    if (sample_curve(track.rotation, t, tmp)) r.rotation = normalize(Quat{tmp[0], tmp[1], tmp[2], tmp[3]});
    if (sample_curve(track.scale_shear, t, tmp)) std::copy(tmp, tmp + 9, r.scale_shear.m);
    return r;
}

namespace {

std::vector<std::string> name_paths(const std::vector<GrnBone>& skel) {
    std::vector<std::string> paths(skel.size());
    for (size_t b = 0; b < skel.size(); ++b)
        paths[b] = b == 0 ? skel[b].name : paths[skel[b].parent] + "/" + skel[b].name;
    return paths;
}

}  // namespace

AnimationBinding bind_animation(const std::vector<GrnBone>& model_skeleton, const GrnFile& motion) {
    AnimationBinding bnd;
    bnd.track_for_bone.assign(model_skeleton.size(), -1);
    const std::vector<std::string> model_paths = name_paths(model_skeleton);
    const std::vector<std::string> motion_paths = name_paths(motion.skeleton);
    std::map<std::string, int> by_path, by_name;
    std::map<std::string, int> name_count;
    for (size_t b = 0; b < model_skeleton.size(); ++b) {
        by_path.emplace(model_paths[b], int(b));
        by_name.emplace(model_skeleton[b].name, int(b));
        ++name_count[model_skeleton[b].name];
    }
    for (size_t t = 0; t < motion.animation.tracks.size(); ++t) {
        const GrnTrack& tr = motion.animation.tracks[t];
        int bone = -1;
        if (tr.bone >= 0 && size_t(tr.bone) < motion_paths.size()) {
            auto it = by_path.find(motion_paths[size_t(tr.bone)]);
            if (it != by_path.end()) bone = it->second;
        }
        if (bone < 0 && name_count[tr.name] == 1) bone = by_name[tr.name];
        if (bone < 0) continue;
        if (bnd.track_for_bone[size_t(bone)] < 0) ++bnd.bound;
        bnd.track_for_bone[size_t(bone)] = int(t);  // spätere Spur gewinnt (FX_*_IDLE_BH haben zwei je Knochen)
    }
    return bnd;
}

std::vector<Mat34> bind_pose_world(const std::vector<GrnBone>& skeleton, float scale) {
    std::vector<Mat34> world;
    pose_world(skeleton, nullptr, nullptr, 0, scale, world);
    return world;
}

void pose_world(const std::vector<GrnBone>& skeleton, const GrnAnimation* anim, const AnimationBinding* binding,
                float time, float scale, std::vector<Mat34>& world) {
    world.resize(skeleton.size());
    for (size_t b = 0; b < skeleton.size(); ++b) {
        const GrnBone& bone = skeleton[b];
        BoneTransform tf{bone.translation, bone.rotation, bone.scale_shear};
        if (anim && binding && b < binding->track_for_bone.size() && binding->track_for_bone[b] >= 0)
            tf = sample_track(anim->tracks[size_t(binding->track_for_bone[b])], time, tf);
        const Mat34 local = compose_trs(tf.translation * scale, tf.rotation, tf.scale_shear);
        world[b] = b == 0 ? local : world[bone.parent] * local;
    }
}

void blend_world(const std::vector<GrnBone>& skeleton, const PoseSource& from, const PoseSource& to, float weight,
                 float scale, std::vector<Mat34>& world) {
    world.resize(skeleton.size());
    const float w = std::clamp(weight, 0.0f, 1.0f);
    auto sample = [](const GrnBone& bone, size_t b, const PoseSource& src) {
        BoneTransform tf{bone.translation, bone.rotation, bone.scale_shear};
        if (src.anim && src.binding && b < src.binding->track_for_bone.size() && src.binding->track_for_bone[b] >= 0)
            tf = sample_track(src.anim->tracks[size_t(src.binding->track_for_bone[b])], src.time, tf);
        return tf;
    };
    for (size_t b = 0; b < skeleton.size(); ++b) {
        const GrnBone& bone = skeleton[b];
        const BoneTransform a = sample(bone, b, from);
        BoneTransform tf = sample(bone, b, to);
        tf.translation = a.translation * (1 - w) + tf.translation * w;
        const Quat &p = a.rotation, &q = tf.rotation;
        // Kürzerer Weg zwischen den Drehungen.
        const float sign = dot(p, q) < 0 ? -1.0f : 1.0f;
        tf.rotation = normalize(Quat{p.x * (1 - w) * sign + q.x * w, p.y * (1 - w) * sign + q.y * w,
                                     p.z * (1 - w) * sign + q.z * w, p.w * (1 - w) * sign + q.w * w});
        for (int i = 0; i < 9; ++i) tf.scale_shear.m[i] = a.scale_shear.m[i] * (1 - w) + tf.scale_shear.m[i] * w;
        const Mat34 local = compose_trs(tf.translation * scale, tf.rotation, tf.scale_shear);
        world[b] = b == 0 ? local : world[bone.parent] * local;
    }
}

}  // namespace sacred
