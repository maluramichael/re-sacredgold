// Modelle und Bewegungen gegen die echten Spieldaten (GOG 2.28): alle MDL-Einträge, jede Granny-Datei.
// Erwartete Zahlen aus OpenSacred docs/02-data-formats.md §4.1 und §4.2 (dort mit grn_dump.py belegt),
// hier mit dem eigenen Leser nachgezählt.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "assets/texture.h"
#include "check.h"
#include "core/file.h"
#include "model/anim.h"
#include "model/equipment.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "model/raster.h"
#include "model/render.h"
#include "platform/row_pool.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string num(uint64_t v) {
    return std::to_string(v);
}

bool finite3(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct Stats {
    uint32_t files = 0, failed = 0, crc_bad = 0, placeholders = 0;
    uint32_t model_files = 0, motion_files = 0;
    uint64_t bones_models = 0, bones_motions = 0;
    uint64_t meshes_models = 0, meshes_motions = 0, positions = 0, normals = 0, triangles = 0;
    uint32_t model_files_with_mesh = 0, motion_files_with_mesh = 0, motion_files_with_tracks = 0;
    uint64_t tracks_motions = 0, tracks_models = 0, tracks_split = 0, tracks_interleaved = 0;
    uint64_t skinned_meshes = 0, rigid_meshes = 0, empty_meshes = 0, over4 = 0;
    uint64_t vertices_bad_weight = 0, max_influences = 0;
    uint64_t tex_formats[8] = {};
    uint64_t mat_texture = 0, mat_color = 0;
    uint64_t passes = 0, tri_unclaimed = 0, tri_claimed_twice = 0;
    uint64_t bind_entries = 0, bind_entries_fit = 0;
    uint64_t curve_bad_times = 0, curve_bad_mode = 0, sample_bad = 0;
    float min_duration = 1e9f, max_duration = 0;
    uint64_t tex_refs = 0, tex_found = 0, tex_embedded_only = 0;
    std::set<std::string> tex_missing;
    uint32_t slots_bad = 0, slots_filled = 0;
};

// Positionen eines Knochens im Knochenraum der Ruhelage müssen in seiner Hülle liegen (OpenSacred §4.2:
// "The radius and the box bound the positions weighted on that bone in the bone's bind-pose frame").
void check_bind_bounds(const GrnFile& f, Stats& s) {
    if (f.skeleton.empty()) return;
    const std::vector<Mat34> bind = bind_pose_world(f.skeleton);
    for (const GrnMesh& m : f.meshes) {
        for (size_t k = 0; k < m.bones.size(); ++k) {
            const GrnBoneBinding& bb = m.bones[k];
            const Mat34 inv = inverse(bind[bb.bone]);
            bool any = false, fit = true;
            const float ext = (std::max)({1.0f, std::fabs(bb.min.x), std::fabs(bb.min.y), std::fabs(bb.min.z),
                                          std::fabs(bb.max.x), std::fabs(bb.max.y), std::fabs(bb.max.z)});
            const float tol = 0.005f * ext;
            for (uint32_t p = 0; p < m.positions.size(); ++p) {
                bool on = m.rigid();
                if (!on)
                    for (uint32_t w = m.weight_start[p]; w < m.weight_start[p + 1]; ++w)
                        if (m.weights[w].local_bone == k && m.weights[w].weight > 0) on = true;
                if (!on) continue;
                any = true;
                const Vec3 q = inv.transform_point(m.positions[p]);
                if (q.x < bb.min.x - tol || q.y < bb.min.y - tol || q.z < bb.min.z - tol || q.x > bb.max.x + tol ||
                    q.y > bb.max.y + tol || q.z > bb.max.z + tol)
                    fit = false;
            }
            if (!any) continue;
            ++s.bind_entries;
            if (fit) ++s.bind_entries_fit;
        }
    }
}

void check_curves(const GrnFile& f, bool is_model, Stats& s) {
    for (const GrnTrack& t : f.animation.tracks) {
        for (const GrnCurve* c : {&t.translation, &t.rotation, &t.scale_shear}) {
            if (c->mode > 2) ++s.curve_bad_mode;
            for (size_t k = 0; k < c->times.size(); ++k)
                if ((k == 0 && c->times[0] != 0.0f) || (k > 0 && !(c->times[k] > c->times[k - 1]))) {
                    ++s.curve_bad_times;
                    break;
                }
        }
        // Mitte der Spur abtasten: endliche Werte.
        const BoneTransform bt = sample_track(t, f.animation.duration * 0.5f, BoneTransform{});
        if (!finite3(bt.translation) || !std::isfinite(bt.rotation.w)) ++s.sample_bad;
    }
    if (!is_model && !f.animation.tracks.empty()) {
        s.min_duration = (std::min)(s.min_duration, f.animation.duration);
        s.max_duration = (std::max)(s.max_duration, f.animation.duration);
    }
}

void count_file(const GrnFile& f, bool is_model, TextureLookup& tex, Stats& s) {
    (is_model ? s.bones_models : s.bones_motions) += f.skeleton.size();
    (is_model ? s.meshes_models : s.meshes_motions) += f.meshes.size();
    if (!f.meshes.empty()) ++(is_model ? s.model_files_with_mesh : s.motion_files_with_mesh);
    (is_model ? s.tracks_models : s.tracks_motions) += f.animation.tracks.size();
    if (!is_model && !f.animation.tracks.empty()) ++s.motion_files_with_tracks;
    for (const GrnTrack& t : f.animation.tracks) ++(t.interleaved ? s.tracks_interleaved : s.tracks_split);
    for (const GrnMesh& m : f.meshes) {
        if (is_model) {
            s.positions += m.positions.size();
            s.normals += m.normals.size();
            s.triangles += m.triangles.size();
        }
        if (m.triangles.empty())
            ++s.empty_meshes;
        else if (m.rigid())
            ++s.rigid_meshes;
        else
            ++s.skinned_meshes;
        if (m.max_influences > s.max_influences) s.max_influences = m.max_influences;
        for (uint32_t p = 0; !m.rigid() && p < m.positions.size(); ++p) {
            float sum = 0;
            const uint32_t n = m.weight_start[p + 1] - m.weight_start[p];
            if (n > 4) ++s.over4;
            for (uint32_t w = m.weight_start[p]; w < m.weight_start[p + 1]; ++w) sum += m.weights[w].weight;
            if (std::fabs(sum - 1.0f) > 1e-4f) ++s.vertices_bad_weight;
        }
    }
    for (const GrnTexture& t : f.textures)
        if (t.format < 8) ++s.tex_formats[t.format];
    for (const GrnMaterial& m : f.materials) {
        if (m.texture >= 0) {
            ++s.mat_texture;
            ++s.tex_refs;
            const GrnTexture& t = f.textures[size_t(m.texture)];
            if (tex.contains(t.name))
                ++s.tex_found;
            else if (t.format != kGrnTexExternal)
                ++s.tex_embedded_only;
            else
                s.tex_missing.insert(to_upper_ascii(t.name));
        } else if (m.has_color) {
            ++s.mat_color;
        }
    }
    // Jedes Dreieck eines gezeichneten Netzes genau einmal in einem Durchgang.
    std::vector<std::vector<uint8_t>> claims(f.meshes.size());
    for (size_t m = 0; m < f.meshes.size(); ++m) claims[m].assign(f.meshes[m].triangles.size(), 0);
    std::vector<char> has_pass(f.meshes.size(), 0);
    for (const GrnPass& p : f.passes) {
        ++s.passes;
        has_pass[p.mesh] = 1;
        for (const GrnPassTriangle& t : p.triangles)
            if (claims[p.mesh][t.triangle] < 255) ++claims[p.mesh][t.triangle];
    }
    for (size_t m = 0; m < f.meshes.size(); ++m) {
        if (!has_pass[m]) continue;
        for (uint8_t c : claims[m]) {
            if (c == 0) ++s.tri_unclaimed;
            if (c > 1) ++s.tri_claimed_twice;
        }
    }
    check_bind_bounds(f, s);
    check_curves(f, is_model, s);
}

}  // namespace

SACRED_TEST_DATA(model_mdl_headers) {
    ModelPak pak(path_join(game_dir, "PAK/models.pak"));
    check(pak.count() == 4993 && pak.model_count() == 1572 && pak.motion_count() == 3421,
          "models.pak: " + num(pak.count()) + " = " + num(pak.model_count()) + " Modelle + " + num(pak.motion_count()) +
              " Bewegungen");
    check(pak.model_desc_size() == 1194 && pak.motion_desc_size() == 256 && pak.header_x() == 13268,
          "models.pak: ModelDesc 1194, MotionDesc 256, X 13268");
    ModelPak p3(path_join(game_dir, "PAK/models03.pak"));
    check(p3.count() == 4 && p3.model_count() == 2 && p3.motion_count() == 2,
          "models03.pak: 4 = 2 Modelle + 2 Bewegungen");
    check(pak.entry(0).name == "INVALID_MODEL" && pak.entry(1572).name == "INVALID_MOTION" &&
              p3.entry(1).name == "KROMBACHER.GRN" && p3.entry(3).name == "BO02_ACTIVATE.GRN",
          "Platzhalter INVALID_MODEL/INVALID_MOTION, models03.pak mit KROMBACHER.GRN und BO02_ACTIVATE.GRN");
    // Beschreibung: Flags, Verzeichnisgröße 1194 + 2 x Daten bzw. 256 + Daten, Plätze im Bereich.
    uint32_t bad = 0, long_names = 0;
    for (const ModelPak* p : {&pak, &p3}) {
        for (uint32_t i = 0; i < p->count(); ++i) {
            const MdlEntry& e = p->entry(i);
            const bool placeholder = e.data_size == 0;
            const uint16_t want_flags = placeholder ? 0 : (e.is_model ? 3 : 5);
            const uint32_t want_size = e.is_model ? 1194 + 2 * e.data_size : 256 + e.data_size;
            if (e.flags != want_flags || e.dir_size != want_size || e.dir_flags != (e.is_model ? 0x40u : 0x41u)) ++bad;
            if (e.marker != 0xFF) ++long_names;
            if (e.is_model)
                for (uint32_t s = 0; s < 256; ++s)
                    if (e.slots[s] >= p->motion_count() || (s == 0 && e.slots[0] != 0)) ++bad;
        }
    }
    check(bad == 0, "alle Beschreibungen: Flags 3/5/0, Verzeichnisgröße, Bewegungsplätze im Bereich");
    check(long_names == 1 && pak.find("VAMP_WEAPON_SWORDLONG_2HANDED") == 1546,
          "genau ein Name mit 33 Zeichen (VAMP_WEAPON_SWORDLONG_2HANDED.GRN, Eintrag 1546)");
    const MdlEntry& sera = pak.entry(uint32_t(pak.find("SERAPHIM")));
    check(sera.slots[1] != 0 && pak.entry(uint32_t(pak.motion_entry(sera.slots[1]))).name == "SERA_IDLE_BH.GRN",
          "SERAPHIM.GRN Platz 1 ist SERA_IDLE_BH.GRN");
    const int medusa = pak.find("MEDUSA");
    check(medusa > 0 && std::fabs(pak.entry(uint32_t(medusa)).scale[0] - 0.43f) < 1e-4f,
          "MEDUSA.GRN Eigenmaßstab 0,43 (OpenSacred §4.1)");
}

SACRED_TEST_DATA(model_grn_all) {
    const auto t0 = std::chrono::steady_clock::now();
    TextureArchive tex_main(path_join(game_dir, "PAK/texture.pak"));
    TextureArchive tex_add(path_join(game_dir, "PAK/texture03.pak"));
    TextureLookup tex;
    tex.add_archive(&tex_main);
    tex.add_archive(&tex_add);
    Stats s;
    for (const char* name : {"PAK/models.pak", "PAK/models03.pak"}) {
        ModelPak pak(path_join(game_dir, name));
        for (uint32_t i = 0; i < pak.count(); ++i) {
            const MdlEntry& e = pak.entry(i);
            if (e.is_model)
                for (uint32_t sl = 0; sl < 256; ++sl) s.slots_filled += e.slots[sl] != 0;
            if (e.data_size == 0) {
                ++s.placeholders;
                continue;
            }
            ++s.files;
            ++(e.is_model ? s.model_files : s.motion_files);
            try {
                const std::vector<uint8_t> data = pak.read_grn(i);
                const GrnFile f = parse_grn(ByteView(data.data(), data.size()));
                if (!f.crc_ok) ++s.crc_bad;
                count_file(f, e.is_model, tex, s);
            } catch (const std::exception& ex) {
                if (s.failed < 8) std::printf("     %s %u (%s): %s\n", name, i, e.name.c_str(), ex.what());
                ++s.failed;
            }
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     %u Granny-Dateien (%u Modelle, %u Bewegungen, %u Platzhalter) in %.1f s\n", s.files,
                s.model_files, s.motion_files, s.placeholders, secs);
    std::printf("     Knochen %llu in Modellen, %llu in Bewegungen; Netze %llu (+%llu in Bewegungen)\n",
                (unsigned long long)s.bones_models, (unsigned long long)s.bones_motions,
                (unsigned long long)s.meshes_models, (unsigned long long)s.meshes_motions);
    std::printf("     Positionen %llu, Normalen %llu, Dreiecke %llu; gehäutet %llu, starr %llu, leer %llu\n",
                (unsigned long long)s.positions, (unsigned long long)s.normals, (unsigned long long)s.triangles,
                (unsigned long long)s.skinned_meshes, (unsigned long long)s.rigid_meshes,
                (unsigned long long)s.empty_meshes);
    std::printf(
        "     Spuren %llu in Bewegungen, %llu in Modellen (getrennt %llu, verschränkt %llu); Dauer %.2f..%.1f s\n",
        (unsigned long long)s.tracks_motions, (unsigned long long)s.tracks_models, (unsigned long long)s.tracks_split,
        (unsigned long long)s.tracks_interleaved, s.min_duration, s.max_duration);
    std::printf("     Texturen Format 0/1/4/5/7: %llu/%llu/%llu/%llu/%llu; Materialien Textur %llu, Farbe %llu\n",
                (unsigned long long)s.tex_formats[0], (unsigned long long)s.tex_formats[1],
                (unsigned long long)s.tex_formats[4], (unsigned long long)s.tex_formats[5],
                (unsigned long long)s.tex_formats[7], (unsigned long long)s.mat_texture,
                (unsigned long long)s.mat_color);
    std::printf("     Texturnamen in texture.pak: %llu von %llu, nur eingebettet %llu, fehlend %llu (%zu Namen)\n",
                (unsigned long long)s.tex_found, (unsigned long long)s.tex_refs,
                (unsigned long long)s.tex_embedded_only,
                (unsigned long long)(s.tex_refs - s.tex_found - s.tex_embedded_only), s.tex_missing.size());
    std::printf("     Knochenhüllen: %llu von %llu passen; Durchgänge %llu; Ecken mit mehr als 4 Einflüssen %llu\n",
                (unsigned long long)s.bind_entries_fit, (unsigned long long)s.bind_entries,
                (unsigned long long)s.passes, (unsigned long long)s.over4);

    check(s.failed == 0, "alle Granny-Dateien gelesen (" + num(s.files) + ", " + num(s.failed) + " Fehler)");
    check(s.files == 4993 && s.placeholders == 4, "4.993 Dateien und 4 Platzhalter in beiden Archiven");
    check(s.model_files + 2 == 1574 && s.motion_files + 2 == 3423, "1572 + 2 Modelle, 3421 + 2 Bewegungen");
    check(s.crc_bad == 0, "CRC-32 von Sektionstabelle und Sektionen in allen Dateien");
    check(s.bones_models == 70242 && s.bones_motions == 258760, "Knochen: 70.242 in Modellen, 258.760 in Bewegungen");
    check(s.meshes_models == 2555 && s.model_files_with_mesh == 1568 && s.motion_files_with_mesh == 23,
          "2.555 Netze in 1.568 Modelldateien, 23 Bewegungsdateien mit Netzen");
    check(s.positions == 412698 && s.normals == 510181 && s.triangles == 706145,
          "Modelldateien: 412.698 Positionen, 510.181 Normalen, 706.145 Dreiecke");
    check(s.tracks_motions == 258502 && s.tracks_models == 60 && s.motion_files_with_tracks == 3417,
          "Spuren: 258.502 in 3.417 Bewegungen, 60 in Modellen");
    check(s.tracks_split == 255493 && s.tracks_interleaved == 3069, "255.493 getrennte, 3.069 verschränkte Spuren");
    check(s.vertices_bad_weight == 0, "Gewichte jeder Ecke summieren sich zu 1");
    check(s.max_influences <= 7, "höchstens 7 Einflüsse je Ecke (" + num(s.max_influences) + ")");
    check(s.tri_unclaimed == 0 && s.tri_claimed_twice == 0,
          "jedes Dreieck eines gezeichneten Netzes in genau einem Durchgang");
    check(s.bind_entries > 0 && s.bind_entries_fit == s.bind_entries,
          "Positionen liegen in den Knochenhüllen der Ruhelage (T * R * SS ab der Wurzel)");
    check(s.curve_bad_times == 0 && s.curve_bad_mode == 0 && s.sample_bad == 0,
          "Kurvenzeiten steigen streng ab 0, Arten 0 bis 2, Abtastwerte endlich");
    check(s.min_duration >= 0.1f && s.max_duration < 100.0f, "Dauer der Bewegungen 0,15 bis 80,9 s");
    check(s.tex_formats[0] == 6 && s.tex_formats[1] == 9 && s.tex_formats[4] == 126 && s.tex_formats[5] == 129 &&
              s.tex_formats[7] == 1944,
          "Texturformate: 6 RGBX, 9 RGBA, 126 + 129 VTex, 1.944 extern");
    check(s.mat_texture == 2214 && s.mat_color == 325, "Materialien: 2.214 mit Textur, 325 mit Farbe");
    // OpenSacred §4.5: 682 Texturmaterialien ohne Bild (weder in texture.pak noch eingebettet), meist
    // Ausrüstung, die das Spiel über den Texturindex aus Items.pak +0x08 bemalt.
    check(s.tex_refs - s.tex_found - s.tex_embedded_only == 682 && s.tex_embedded_only == 26,
          "Texturnamen: alle bis auf 682 Ausrüstungsmaterialien und 26 nur eingebettete in texture.pak auffindbar");
}

SACRED_TEST_DATA(model_heroes) {
    ModelPak pak(path_join(game_dir, "PAK/models.pak"));
    TextureArchive tex_main(path_join(game_dir, "PAK/texture.pak"));
    TextureLookup tex;
    tex.add_archive(&tex_main);
    auto load = [&](const char* name) {
        const int i = pak.find(name);
        if (i < 0) throw std::runtime_error(std::string(name) + " fehlt");
        const std::vector<uint8_t> d = pak.read_grn(uint32_t(i));
        return parse_grn(ByteView(d.data(), d.size()));
    };
    // OpenSacred docs/02 §4.5 und openheilig "Confirmed against retail": sechs Durchgänge mit
    // 144, 358, 612, 390, 280, 270 Dreiecken und den Texturen Haar, Körper, Arme, Beine, Kopf, Stiefel.
    const GrnFile sera = load("SERAPHIM");
    const uint32_t want_tris[6] = {144, 358, 612, 390, 280, 270};
    const char* want_tex[6] = {"SERA_HAIR", "SERA_BODY", "SERA_ARMS", "SERA_LEGS", "SERA_HEAD", "SERA_BOOTS"};
    bool ok = sera.passes.size() == 6;
    for (size_t p = 0; ok && p < 6; ++p) {
        const GrnPass& ps = sera.passes[p];
        const GrnMaterial& m = sera.materials[size_t(ps.material)];
        ok = ps.triangles.size() == want_tris[p] && m.texture >= 0 &&
             to_upper_ascii(sera.textures[size_t(m.texture)].name) == want_tex[p] &&
             tex.contains(sera.textures[size_t(m.texture)].name);
    }
    check(ok, "SERAPHIM.GRN: 6 Durchgänge 144/358/612/390/280/270 mit Sera_hair, _body, _arms, _legs, _head, _boots");
    check(!sera.skeleton.empty() && sera.skeleton[0].name == "__Root", "SERAPHIM.GRN: Knochen 0 heißt __Root");

    // Ruhelage: Skinning ohne Bewegung lässt jede Position an ihrem Platz.
    ModelInstance inst(sera);
    float err = 0;
    for (size_t m = 0; m < sera.meshes.size(); ++m) {
        std::vector<Mat34> skin;
        const std::vector<Mat34>& w = inst.world();
        const std::vector<Mat34> bind = bind_pose_world(sera.skeleton);
        for (const GrnBoneBinding& bb : sera.meshes[m].bones) skin.push_back(w[bb.bone] * inverse(bind[bb.bone]));
        for (uint32_t p = 0; p < sera.meshes[m].positions.size(); ++p) {
            const Vec3 q = blend_matrix(sera.meshes[m], p, skin).transform_point(sera.meshes[m].positions[p]);
            err = (std::max)(err, length(q - sera.meshes[m].positions[p]));
        }
    }
    check(err < 1e-3f,
          "SERAPHIM.GRN: Skinning in der Ruhelage verschiebt keine Position (" + std::to_string(err) + ")");

    // Bewegung binden: SERA_IDLE_BH bewegt fast alle Knochen der Seraphim.
    const int idle = pak.find("SERA_IDLE_BH", false);
    const std::vector<uint8_t> d = pak.read_grn(uint32_t(idle));
    auto motion = std::make_shared<GrnFile>(parse_grn(ByteView(d.data(), d.size())));
    inst.set_animation(motion);
    std::printf("     SERA_IDLE_BH: %zu Spuren, %d von %zu Knochen gebunden, Dauer %.2f s\n",
                motion->animation.tracks.size(), inst.binding().bound, sera.skeleton.size(), inst.duration());
    check(inst.binding().bound * 10 >= int(sera.skeleton.size()) * 8,
          "SERA_IDLE_BH bindet mindestens 80 % der Knochen");
    inst.update(inst.duration() * 0.5f);
    bool finite = true;
    for (const Mat34& w : inst.world())
        for (float v : w.m) finite = finite && std::isfinite(v);
    check(finite, "Pose mitten in SERA_IDLE_BH endlich");

    // Weitere Helden: alle Texturen ihrer Durchgänge in texture.pak.
    for (const char* hero : {"GLADIATOR", "DWARF", "VLADY_D"}) {
        const GrnFile f = load(hero);
        uint32_t found = 0, refs = 0;
        for (const GrnPass& p : f.passes) {
            const GrnMaterial& m = f.materials[size_t(p.material)];
            if (m.texture < 0) continue;
            ++refs;
            found += tex.contains(f.textures[size_t(m.texture)].name);
        }
        check(refs > 0 && found == refs,
              std::string(hero) + ".GRN: alle " + num(refs) + " Durchgangstexturen gefunden");
    }
}

SACRED_TEST(model_equipment_math) {
    // Zubehör am Träger (model/equipment.h): Namenssuche, getragenes Teil nimmt die Trägerknochen gleichen Namens,
    // gehängtes Teil legt seine Steckdose auf den Trägerknochen (Lage und Drehung, ohne Maßstab).
    auto bone = [](const char* name, uint32_t parent) {
        GrnBone b;
        b.name = name;
        b.parent = parent;
        return b;
    };
    const std::vector<GrnBone> host = {bone("__Root", 0), bone("Bip01", 0), bone("Bip01 R Hand", 1)};
    check(find_bone(host, "bip01 r hand") == 2 && find_bone(host, "Nirgends") == -1,
          "find_bone: Name ohne Groß-/Kleinschreibung");
    std::vector<Mat34> hw(3);
    hw[2].m[3] = 10;
    hw[2].m[7] = 20;
    hw[2].m[11] = 30;
    const std::vector<GrnBone> belt = {bone("__Root", 0), bone("Bip01", 0), bone("Eigener Knochen", 1)};
    const std::vector<Mat34> worn = worn_world(belt, host, hw);
    check(worn.size() == 3 && worn[2].m[3] == 0 && worn[1].m[3] == 0,
          "worn_world: Knochen ohne Namensgleichen nimmt den des Elternknochens");
    const std::vector<GrnBone> sword = {bone("__Root", 0), bone("Bone_weapon_01", 0)};
    std::vector<Mat34> bind(2);
    bind[1].m[3] = 5;                                     // Steckdose 5 Einheiten neben der Wurzel
    bind[1].m[0] = bind[1].m[5] = bind[1].m[10] = 0.23f;  // Maßstab der Steckdose zählt nicht
    const std::vector<Mat34> hung = hung_world(sword, bind, "Bone_weapon_01", host, hw, "Bip01 R Hand");
    check(hung.size() == 2 && std::fabs(hung[1].m[3] - 10) < 1e-4f && std::fabs(hung[1].m[7] - 20) < 1e-4f &&
              std::fabs(hung[1].m[11] - 30) < 1e-4f && std::fabs((hung[1] * inverse(bind[1])).m[0] - 1) < 1e-4f,
          "hung_world: Steckdose liegt auf dem Trägerknochen, die Haut-Matrix trägt keinen Maßstab");
    check(hung_world(sword, bind, "Bone_weapon_01", host, hw, "Fehlt").empty(),
          "hung_world: fehlender Trägerknochen gibt leer");
}

SACRED_TEST(model_vertex_light) {
    DrawOptions o;
    o.ambient = Vec3{0.1f, 0.2f, 0.3f};
    o.lights[0] = {{0, 0, 2}, {0.5f, 0.5f, 1.0f}};
    o.lights[1] = {{1, 0, 0}, {1, 1, 1}};
    const Vec3 front = vertex_light(o, Vec3{0, 0, 1}), away = vertex_light(o, Vec3{0, 0, -1});
    check(std::fabs(front.x - 0.6f) < 1e-5f && std::fabs(front.y - 0.7f) < 1e-5f && front.z == 1.0f,
          "Licht je Kanal: Umgebung plus Richtungslicht, bei 1 gekappt");
    check(away.x == 0.1f && away.z == 0.3f, "abgewandte Normale behält nur die Umgebung");
}

// Zeilenweise Aufteilung auf Fäden (platform/row_pool.h): dasselbe Bild wie in einem Zug, auch mit Alphamischung.
SACRED_TEST(model_raster_rows_threads) {
    Image tex(4, 4);
    for (int i = 0; i < 16; ++i)
        tex.pixels[size_t(i)] = 0x80000000u | uint32_t(i * 16) << 16 | uint32_t(255 - i * 16) << 8 | 0x40u;
    auto draw_all = [&](RenderTarget& rt, int start, int step) {
        ModelRasterState st;
        st.texture = &tex;
        st.alpha_test = false;
        st.row_start = start;
        st.row_step = step;
        for (int t = 0; t < 12; ++t) {
            ModelVertex a, b, c;
            const float o = float(t) * 0.05f;
            a.view = Vec3{-0.8f + o, -0.7f, -2.0f - o};
            b.view = Vec3{0.7f, -0.5f + o, -2.5f};
            c.view = Vec3{0.1f - o, 0.8f, -1.5f - o};
            b.u = 1.0f;
            c.v = 1.0f;
            b.light = Vec3{0.5f, 0.9f, 0.7f};
            draw_triangle(rt, st, a, b, c);
        }
    };
    RenderTarget whole(97, 83), split(97, 83);
    whole.clear(0xff102030u);
    split.clear(0xff102030u);
    draw_all(whole, 0, 1);
    RowPool pool(3);
    pool.run([&](int start, int step) { draw_all(split, start, step); });
    size_t covered = 0;
    for (const uint32_t p : whole.color.pixels) covered += p != 0xff102030u;
    check(pool.slots() == 3 && covered > 500 && whole.color.pixels == split.color.pixels && whole.depth == split.depth,
          "Zeilen auf drei Fäden geteilt ergeben dasselbe Bild und dieselbe Tiefe wie in einem Zug");
}
