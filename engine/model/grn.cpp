#include "model/grn.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace sacred {
namespace {

// Knoten eines Sektionsbaums: Kennung, Index hinter dem eigenen Teilbaum, eigene Daten.
struct Node {
    uint32_t tag = 0;
    uint32_t end = 0;
    ByteView data;
};

struct Section {
    uint32_t tag = 0;
    std::vector<Node> nodes;
};

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("GRN: " + what);
}

std::string hex_tag(uint32_t tag) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04X", unsigned(tag & 0xffff));
    return buf;
}

// Ruft f(index) für jedes direkte Kind von Knoten i auf.
template <typename F>
void for_children(const std::vector<Node>& nodes, uint32_t i, F f) {
    for (uint32_t j = i + 1; j < nodes[i].end; j = nodes[j].end) f(j);
}

// Erstes direktes Kind mit dieser Kennung, sonst UINT32_MAX.
uint32_t child(const std::vector<Node>& nodes, uint32_t i, uint32_t tag) {
    for (uint32_t j = i + 1; j < nodes[i].end; j = nodes[j].end)
        if (nodes[j].tag == tag) return j;
    return UINT32_MAX;
}

uint32_t need_child(const std::vector<Node>& nodes, uint32_t i, uint32_t tag) {
    const uint32_t c = child(nodes, i, tag);
    if (c == UINT32_MAX) fail("Knoten " + hex_tag(nodes[i].tag) + " ohne Kind " + hex_tag(tag));
    return c;
}

uint32_t u32_at(const ByteView& v, size_t off) {
    return v.read<uint32_t>(off);
}
float f32_at(const ByteView& v, size_t off) {
    return v.read<float>(off);
}
Vec3 vec3_at(const ByteView& v, size_t off) {
    return {f32_at(v, off), f32_at(v, off + 4), f32_at(v, off + 8)};
}

Section parse_section(ByteView file, uint32_t tag, uint32_t start, uint32_t end) {
    if (start > end || end > file.size || end - start < 16) fail("Sektion " + hex_tag(tag) + " außerhalb der Datei");
    ByteView s = file.sub(start, end - start);
    const uint32_t n = u32_at(s, 0);
    if (n == 0 || 16 + uint64_t(n) * 12 > s.size) fail("Sektion " + hex_tag(tag) + ": Knotenzahl passt nicht");
    Section sec;
    sec.tag = tag;
    sec.nodes.resize(n);
    std::vector<uint32_t> offs(n);
    for (uint32_t i = 0; i < n; ++i) {
        const size_t p = 16 + size_t(i) * 12;
        sec.nodes[i].tag = u32_at(s, p);
        offs[i] = u32_at(s, p + 4);
        const uint32_t desc = u32_at(s, p + 8);
        if ((sec.nodes[i].tag >> 16) != 0xCA5E) fail("Sektion " + hex_tag(tag) + ": fremde Kennung");
        if (uint64_t(i) + 1 + desc > n) fail("Sektion " + hex_tag(tag) + ": Nachfahren über das Ende");
        sec.nodes[i].end = i + 1 + desc;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t a = offs[i], b = i + 1 < n ? offs[i + 1] : uint32_t(s.size);
        if (a < 16 + n * 12 || a > b || b > s.size) fail("Sektion " + hex_tag(tag) + ": Knotenoffsets nicht steigend");
        sec.nodes[i].data = s.sub(a, b - a);
    }
    // Teilbäume müssen in den Teilbaum des Elternknotens passen.
    std::vector<uint32_t> stack;
    for (uint32_t i = 0; i < n; ++i) {
        while (!stack.empty() && stack.back() <= i) stack.pop_back();
        if (!stack.empty() && sec.nodes[i].end > stack.back())
            fail("Sektion " + hex_tag(tag) + ": Teilbäume überlappen");
        stack.push_back(sec.nodes[i].end);
    }
    if (sec.nodes[n - 1].tag != kGrnEnd) fail("Sektion " + hex_tag(tag) + " ohne Abschluss CA5EFFFF");
    return sec;
}

struct Parser {
    GrnFile& out;
    const std::vector<Node>& nodes;
    std::vector<uint32_t> form_meshes;  // Formnetz -> Netznummer ab 1
    std::vector<std::vector<GrnBoneBinding>> form_bindings;
    std::vector<uint32_t> bone_channels;  // Knochen -> Kanal ab 1

    const std::string& str(uint32_t i) const {
        if (i >= out.strings.size()) fail("Zeichenkette " + std::to_string(i) + " fehlt");
        return out.strings[i];
    }

    // Objektverweis 0F04 unter Knoten i (Nummer ab 1), 0 wenn keiner.
    uint32_t reference(uint32_t i) const {
        const uint32_t r = child(nodes, i, kGrnReference);
        if (r == UINT32_MAX) return 0;
        const uint32_t obj = u32_at(nodes[r].data, 0);
        if (obj == 0 || obj > out.objects.size()) fail("Objektverweis " + std::to_string(obj) + " außerhalb");
        return obj;
    }
    std::string object_name(uint32_t obj) const { return obj ? out.objects[obj - 1].name : std::string(); }
    std::string channel_name(uint32_t channel) const {
        if (channel == 0 || channel > out.channels.size()) fail("Kanal " + std::to_string(channel) + " außerhalb");
        return object_name(out.channels[channel - 1]);
    }

    void strings(uint32_t i) {
        const ByteView& d = nodes[i].data;
        const uint32_t count = u32_at(d, 0), len = u32_at(d, 4);
        if (8 + uint64_t(len) > d.size) fail("Zeichenkettentabelle länger als ihr Knoten");
        if (count > len) fail("mehr Zeichenketten als Bytes");
        ByteReader r(d.sub(8, len));
        out.strings.reserve(count);
        for (uint32_t k = 0; k < count; ++k) out.strings.push_back(r.cstring());
    }

    void objects(uint32_t i) {
        for_children(nodes, i, [&](uint32_t o) {
            if (nodes[o].tag != kGrnObject) return;
            GrnObject obj;
            for_children(nodes, o, [&](uint32_t props) {
                if (nodes[props].tag != kGrnProperties) return;
                for_children(nodes, props, [&](uint32_t p) {
                    if (nodes[p].tag != kGrnProperty) return;
                    const std::string& key = str(u32_at(nodes[p].data, 0));
                    const uint32_t vals = child(nodes, p, kGrnValues);
                    if (vals == UINT32_MAX) return;
                    const uint32_t v = child(nodes, vals, kGrnValue);
                    if (v == UINT32_MAX) return;
                    const std::string& value = str(u32_at(nodes[v].data, 4));
                    if (key == "__ObjectName")
                        obj.name = value;
                    else if (key == "__FileName")
                        obj.file_name = value;
                });
            });
            out.objects.push_back(obj);
        });
    }

    void channels(uint32_t i) {
        for_children(nodes, i, [&](uint32_t c) {
            if (nodes[c].tag != kGrnChannel) return;
            out.channels.push_back(reference(c));
        });
    }

    void skeleton(uint32_t i) {
        uint32_t count = 0;
        for_children(nodes, i, [&](uint32_t sk) {
            if (nodes[sk].tag != kGrnSkeleton) return;
            if (++count > 1) fail("mehr als ein Skelett");
            const uint32_t list = need_child(nodes, sk, kGrnBoneList);
            for_children(nodes, list, [&](uint32_t b) {
                if (nodes[b].tag != kGrnBone) return;
                const ByteView& d = nodes[b].data;
                if (d.size < 68) fail("Knochen kürzer als 68 Byte");
                GrnBone bone;
                bone.parent = u32_at(d, 0);
                bone.translation = vec3_at(d, 4);
                bone.rotation = {f32_at(d, 16), f32_at(d, 20), f32_at(d, 24), f32_at(d, 28)};
                for (int k = 0; k < 9; ++k) bone.scale_shear.m[k] = f32_at(d, 32 + size_t(k) * 4);
                out.skeleton.push_back(bone);
            });
        });
        for (size_t b = 0; b < out.skeleton.size(); ++b) {
            const uint32_t p = out.skeleton[b].parent;
            // Wurzel zeigt auf sich selbst, jeder andere Elternknochen steht vor dem Kind.
            if (b == 0 ? p != 0 : p >= b) fail("Knochen " + std::to_string(b) + ": Elternteil " + std::to_string(p));
        }
    }

    void form(uint32_t i) {
        uint32_t count = 0;
        for_children(nodes, i, [&](uint32_t f) {
            if (nodes[f].tag != kGrnForm) return;
            if (++count > 1) fail("mehr als eine Form");
            const uint32_t sks = child(nodes, f, kGrnFormSkeletons);
            if (sks != UINT32_MAX) {
                for_children(nodes, sks, [&](uint32_t s) {
                    if (nodes[s].tag != kGrnFormSkeleton) return;
                    const uint32_t ch = child(nodes, s, kGrnFormBoneChannels);
                    if (ch == UINT32_MAX) return;
                    const ByteView& d = nodes[ch].data;
                    for (size_t k = 0; k + 4 <= d.size; k += 4) bone_channels.push_back(u32_at(d, k));
                });
            }
            const uint32_t ms = child(nodes, f, kGrnFormMeshes);
            if (ms == UINT32_MAX) return;
            for_children(nodes, ms, [&](uint32_t m) {
                if (nodes[m].tag != kGrnFormMesh) return;
                form_meshes.push_back(u32_at(nodes[m].data, 0));
                std::vector<GrnBoneBinding> binds;
                const uint32_t bl = child(nodes, m, kGrnFormBoneBindings);
                if (bl != UINT32_MAX) {
                    for_children(nodes, bl, [&](uint32_t b) {
                        if (nodes[b].tag != kGrnFormBoneBinding) return;
                        const ByteView& d = nodes[b].data;
                        GrnBoneBinding bb;
                        bb.bone = u32_at(d, 0);
                        bb.radius = f32_at(d, 4);
                        bb.min = vec3_at(d, 8);
                        bb.max = vec3_at(d, 20);
                        binds.push_back(bb);
                    });
                }
                form_bindings.push_back(std::move(binds));
            });
        });
    }

    static std::vector<Vec3> vec3_list(const ByteView& d, const char* what) {
        if (d.size % 12) fail(std::string(what) + ": Größe kein Vielfaches von 12");
        std::vector<Vec3> v(d.size / 12);
        for (size_t k = 0; k < v.size(); ++k) v[k] = vec3_at(d, k * 12);
        return v;
    }

    void meshes(uint32_t i) {
        for_children(nodes, i, [&](uint32_t m) {
            if (nodes[m].tag != kGrnMesh) return;
            GrnMesh mesh;
            mesh.name = object_name(reference(m));
            const uint32_t vd = child(nodes, m, kGrnVertexData);
            if (vd != UINT32_MAX) {
                const uint32_t vs = need_child(nodes, vd, kGrnVertexSet);
                for_children(nodes, vs, [&](uint32_t a) {
                    if (nodes[a].tag == kGrnPositions)
                        mesh.positions = vec3_list(nodes[a].data, "Positionen");
                    else if (nodes[a].tag == kGrnNormals)
                        mesh.normals = vec3_list(nodes[a].data, "Normalen");
                    else if (nodes[a].tag == kGrnTexCoordSets) {
                        for_children(nodes, a, [&](uint32_t t) {
                            if (nodes[t].tag != kGrnTexCoords) return;
                            const ByteView& d = nodes[t].data;
                            if (u32_at(d, 0) != 3) fail("Texturkoordinaten nicht dreiteilig");
                            mesh.tex_coord_sets.push_back(vec3_list(d.from(4), "Texturkoordinaten"));
                        });
                    }
                });
            }
            const uint32_t w = child(nodes, m, kGrnWeights);
            if (w != UINT32_MAX) {
                const ByteView& d = nodes[w].data;
                ByteReader r(d);
                const uint32_t count = r.u32();
                r.u32();  // höchster lokaler Knochen
                mesh.max_influences = r.u32();
                if (count) {
                    if (count != mesh.positions.size()) fail("Gewichte: Anzahl ungleich Positionen");
                    mesh.weight_start.resize(size_t(count) + 1);
                    for (uint32_t v = 0; v < count; ++v) {
                        mesh.weight_start[v] = uint32_t(mesh.weights.size());
                        const uint32_t n = r.u32();
                        if (n == 0 || n > 64) fail("Gewichte: Anzahl Einflüsse " + std::to_string(n));
                        for (uint32_t k = 0; k < n; ++k) {
                            GrnWeight gw;
                            gw.local_bone = r.u32();
                            gw.weight = r.read<float>();
                            mesh.weights.push_back(gw);
                        }
                    }
                    mesh.weight_start[count] = uint32_t(mesh.weights.size());
                }
            }
            const uint32_t t = child(nodes, m, kGrnTriangles);
            if (t != UINT32_MAX) {
                const ByteView& d = nodes[t].data;
                if (d.size % 24) fail("Dreiecke: Größe kein Vielfaches von 24");
                mesh.triangles.resize(d.size / 24);
                for (size_t k = 0; k < mesh.triangles.size(); ++k)
                    for (int c = 0; c < 3; ++c) {
                        mesh.triangles[k].position[c] = u32_at(d, k * 24 + size_t(c) * 4);
                        mesh.triangles[k].normal[c] = u32_at(d, k * 24 + 12 + size_t(c) * 4);
                    }
            }
            out.meshes.push_back(std::move(mesh));
        });
    }

    void textures(uint32_t i) {
        for_children(nodes, i, [&](uint32_t t) {
            if (nodes[t].tag != kGrnTexture) return;
            GrnTexture tex;
            const uint32_t obj = reference(t);
            if (obj) {
                tex.name = out.objects[obj - 1].name;
                tex.file_name = out.objects[obj - 1].file_name;
            }
            const uint32_t imgs = child(nodes, t, kGrnTextureImages);
            if (imgs != UINT32_MAX) {
                const uint32_t img = child(nodes, imgs, kGrnTextureImage);
                if (img != UINT32_MAX) {
                    const ByteView& d = nodes[img].data;
                    tex.width = u32_at(d, 0);
                    tex.height = u32_at(d, 4);
                    tex.format = u32_at(d, 8);
                    tex.payload_size = uint32_t(d.size - 12);
                    if (tex.format == kGrnTexRgbx || tex.format == kGrnTexRgba) {
                        const uint64_t texels = uint64_t(tex.width) * tex.height;
                        if (texels > (d.size - 12) / 4) fail("Rohtextur kürzer als Breite x Höhe x 4");
                        tex.payload.assign(d.data + 12, d.data + 12 + size_t(texels) * 4);
                    }
                }
            }
            out.textures.push_back(std::move(tex));
        });
    }

    void materials(uint32_t i) {
        for_children(nodes, i, [&](uint32_t m) {
            if (nodes[m].tag != kGrnMaterial) return;
            GrnMaterial mat;
            mat.name = object_name(reference(m));
            const uint32_t tx = child(nodes, m, kGrnMaterialTexture);
            if (tx != UINT32_MAX) {
                const uint32_t ref = u32_at(nodes[tx].data, 4);
                if (ref == 0 || ref > out.textures.size())
                    fail("Material: Textur " + std::to_string(ref) + " außerhalb");
                mat.texture = int(ref - 1);
            }
            const uint32_t col = child(nodes, m, kGrnMaterialColor);
            if (col != UINT32_MAX) {
                mat.has_color = true;
                for (int k = 0; k < 4; ++k) mat.color[k] = f32_at(nodes[col].data, size_t(k) * 4);
            }
            out.materials.push_back(mat);
        });
    }

    void model(uint32_t i) {
        for_children(nodes, i, [&](uint32_t mo) {
            if (nodes[mo].tag != kGrnModel) return;
            const uint32_t list = child(nodes, mo, kGrnPassList);
            if (list == UINT32_MAX) return;
            for_children(nodes, list, [&](uint32_t p) {
                if (nodes[p].tag != kGrnPass) return;
                GrnPass pass;
                const uint32_t fm = u32_at(nodes[p].data, 0), mat = u32_at(nodes[p].data, 4);
                if (fm >= form_meshes.size()) fail("Durchgang: Formnetz " + std::to_string(fm) + " außerhalb");
                const uint32_t mesh = form_meshes[fm];
                if (mesh == 0 || mesh > out.meshes.size())
                    fail("Formnetz: Netz " + std::to_string(mesh) + " außerhalb");
                pass.mesh = mesh - 1;
                if (mat == 0 || mat > out.materials.size())
                    fail("Durchgang: Material " + std::to_string(mat) + " außerhalb");
                pass.material = int(mat - 1);
                // Zwei Quellen in fester Folge: Farbe, dann Texturkoordinaten (OpenSacred docs/02 §4.2).
                const uint32_t src = need_child(nodes, p, kGrnPassSources);
                std::vector<GrnPassSource> sources;
                for_children(nodes, src, [&](uint32_t s) {
                    GrnPassSource ps;
                    if (nodes[s].tag == kGrnPassSourceConst) {
                        ps.constant = true;
                        ps.value = vec3_at(nodes[s].data, 0);
                    } else if (nodes[s].tag == kGrnPassSourceSet) {
                        ps.constant = false;
                        ps.set = u32_at(nodes[s].data, 0);
                    } else {
                        return;
                    }
                    sources.push_back(ps);
                });
                if (sources.size() != 2) fail("Durchgang mit " + std::to_string(sources.size()) + " Quellen");
                pass.color = sources[0];
                pass.uv = sources[1];
                const uint32_t sets = (pass.color.constant ? 0u : 1u) + (pass.uv.constant ? 0u : 1u);
                const uint32_t tri = need_child(nodes, p, kGrnPassTriangles);
                ByteReader r(nodes[tri].data);
                const uint32_t n = r.u32();
                if (uint64_t(n) * (4 + 12 * sets) > r.remaining()) fail("Durchgang: Dreiecksliste zu kurz");
                pass.triangles.resize(n);
                for (uint32_t k = 0; k < n; ++k) {
                    GrnPassTriangle& pt = pass.triangles[k];
                    pt.triangle = r.u32();
                    for (int c = 0; c < 3; ++c) {
                        if (!pass.color.constant) pt.color_index[c] = r.u32();
                        if (!pass.uv.constant) pt.uv_index[c] = r.u32();
                    }
                }
                out.passes.push_back(std::move(pass));
            });
        });
    }

    static void read_floats(ByteReader& r, std::vector<float>& dst, size_t n) {
        dst.resize(n);
        for (size_t k = 0; k < n; ++k) dst[k] = r.read<float>();
    }

    // The search for the key at a time (model/anim.cpp) needs numbers that do not go back.
    static void check_times(const std::vector<float>& times) {
        for (size_t k = 0; k < times.size(); ++k)
            if (!std::isfinite(times[k]) || (k > 0 && times[k] < times[k - 1])) fail("Spur: Zeiten nicht aufsteigend");
    }

    void animation(uint32_t i) {
        for_children(nodes, i, [&](uint32_t a) {
            if (nodes[a].tag != kGrnAnimation) return;
            const uint32_t list = child(nodes, a, kGrnTrackList);
            if (list == UINT32_MAX) return;
            for_children(nodes, list, [&](uint32_t t) {
                if (nodes[t].tag != kGrnTrack) return;
                const ByteView& d = nodes[t].data;
                ByteReader r(d);
                GrnTrack tr;
                tr.channel = r.u32();
                tr.name = channel_name(tr.channel);
                r.u32();
                const uint32_t layout = r.u32();
                tr.translation.stride = 3;
                tr.rotation.stride = 4;
                tr.scale_shear.stride = 9;
                if (layout == 1) {
                    // Getrennt: 52-Byte-Kopf, Zeiten der drei Kurven, dann die Schlüssel.
                    tr.translation.mode = r.u32();
                    tr.rotation.mode = r.u32();
                    tr.scale_shear.mode = r.u32();
                    const uint32_t nt = r.u32(), nq = r.u32(), ns = r.u32();
                    r.skip(16);  // Zeitwähler 0, 1, 2 und ein Nullwort
                    if (52 + uint64_t(nt) * 16 + uint64_t(nq) * 20 + uint64_t(ns) * 40 != d.size)
                        fail("Spur: Größe passt nicht zu den Schlüsselzahlen");
                    read_floats(r, tr.translation.times, nt);
                    read_floats(r, tr.rotation.times, nq);
                    read_floats(r, tr.scale_shear.times, ns);
                    read_floats(r, tr.translation.values, size_t(nt) * 3);
                    read_floats(r, tr.rotation.values, size_t(nq) * 4);
                    read_floats(r, tr.scale_shear.values, size_t(ns) * 9);
                } else if (layout == 0) {
                    // Verschränkt: Bilder zu 68 Byte, f32 Zeit, Verschiebung, Drehung, Skalierung/Scherung.
                    tr.interleaved = true;
                    if ((d.size - 12) % 68) fail("verschränkte Spur: Größe kein Vielfaches von 68");
                    const size_t frames = (d.size - 12) / 68;
                    for (GrnCurve* c : {&tr.translation, &tr.rotation, &tr.scale_shear}) {
                        c->mode = 1;  // lineare Folge von Abtastwerten (vermutet, OpenSacred §4.5 macht es so)
                        c->times.resize(frames);
                        c->values.resize(frames * c->stride);
                    }
                    for (size_t f = 0; f < frames; ++f) {
                        const float time = r.read<float>();
                        tr.translation.times[f] = tr.rotation.times[f] = tr.scale_shear.times[f] = time;
                        for (int k = 0; k < 3; ++k) tr.translation.values[f * 3 + size_t(k)] = r.read<float>();
                        for (int k = 0; k < 4; ++k) tr.rotation.values[f * 4 + size_t(k)] = r.read<float>();
                        for (int k = 0; k < 9; ++k) tr.scale_shear.values[f * 9 + size_t(k)] = r.read<float>();
                    }
                } else {
                    fail("Spur mit unbekannter Anordnung " + std::to_string(layout));
                }
                for (const GrnCurve* c : {&tr.translation, &tr.rotation, &tr.scale_shear}) {
                    check_times(c->times);
                    if (!c->times.empty() && c->times.back() > out.animation.duration)
                        out.animation.duration = c->times.back();
                }
                out.animation.tracks.push_back(std::move(tr));
            });
        });
    }

    void resolve() {
        // Knochennamen über die Kanäle der Form (OpenSacred docs/02 §4.2 "Bone names").
        if (!out.skeleton.empty()) {
            if (bone_channels.size() != out.skeleton.size()) fail("Form: Kanalzahl ungleich Knochenzahl");
            for (size_t b = 0; b < out.skeleton.size(); ++b) {
                out.skeleton[b].channel = bone_channels[b];
                out.skeleton[b].name = channel_name(bone_channels[b]);
            }
        }
        // Formnetze binden Knochen an Netze.
        for (size_t f = 0; f < form_meshes.size(); ++f) {
            const uint32_t mesh = form_meshes[f];
            if (mesh == 0 || mesh > out.meshes.size()) fail("Formnetz: Netz " + std::to_string(mesh) + " außerhalb");
            out.meshes[mesh - 1].bones = form_bindings[f];
            for (const GrnBoneBinding& bb : form_bindings[f])
                if (bb.bone >= out.skeleton.size()) fail("Formnetz: Knochen " + std::to_string(bb.bone) + " außerhalb");
        }
        // Spur -> Knochen des eigenen Skeletts.
        for (GrnTrack& tr : out.animation.tracks)
            for (size_t b = 0; b < bone_channels.size(); ++b)
                if (bone_channels[b] == tr.channel) tr.bone = int(b);
        validate();
    }

    // Alle Indizes im Bereich, sonst Ausnahme: so kann der Zeichner ohne weitere Prüfung zugreifen.
    void validate() const {
        for (size_t m = 0; m < out.meshes.size(); ++m) {
            const GrnMesh& mesh = out.meshes[m];
            const std::string at = "Netz " + std::to_string(m) + ": ";
            for (const GrnTriangle& t : mesh.triangles)
                for (int c = 0; c < 3; ++c)
                    if (t.position[c] >= mesh.positions.size() || t.normal[c] >= mesh.normals.size())
                        fail(at + "Dreiecksindex außerhalb");
            for (const GrnWeight& w : mesh.weights)
                if (w.local_bone >= mesh.bones.size()) fail(at + "Gewicht auf lokalen Knochen außerhalb");
            if (mesh.rigid() && mesh.bones.size() > 1) fail(at + "starres Netz mit mehreren Knochen");
        }
        for (const GrnPass& p : out.passes) {
            const GrnMesh& mesh = out.meshes[p.mesh];
            const size_t ncolor =
                p.color.constant
                    ? 0
                    : (p.color.set < mesh.tex_coord_sets.size() ? mesh.tex_coord_sets[p.color.set].size() : SIZE_MAX);
            const size_t nuv =
                p.uv.constant
                    ? 0
                    : (p.uv.set < mesh.tex_coord_sets.size() ? mesh.tex_coord_sets[p.uv.set].size() : SIZE_MAX);
            if (ncolor == SIZE_MAX || nuv == SIZE_MAX) fail("Durchgang: Koordinatensatz fehlt");
            for (const GrnPassTriangle& t : p.triangles) {
                if (t.triangle >= mesh.triangles.size()) fail("Durchgang: Dreieck außerhalb");
                for (int c = 0; c < 3; ++c)
                    if ((!p.color.constant && t.color_index[c] >= ncolor) || (!p.uv.constant && t.uv_index[c] >= nuv))
                        fail("Durchgang: Satzindex außerhalb");
            }
        }
    }
};

}  // namespace

uint32_t crc32_ieee(ByteView data, uint32_t crc) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < data.size; ++i) crc = table[(crc ^ data.data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

GrnFile parse_grn(ByteView file) {
    if (file.size < 0x60 + 20) fail("Datei zu kurz");
    if (u32_at(file, 0x40) != 0xCA5E0000) fail("Wurzelkennung CA5E0000 fehlt");
    GrnFile out;
    out.section_count = u32_at(file, 0x44);
    if (out.section_count == 0 || out.section_count > 16) fail("Sektionszahl " + std::to_string(out.section_count));
    const uint32_t table_crc = u32_at(file, 0x48);
    if (uint64_t(u32_at(file, 0x50)) + 0x40 != file.size) fail("Größe im Wurzelkopf passt nicht zur Datei");
    const ByteView table = file.sub(0x60, size_t(out.section_count) * 20);
    bool crc_ok = crc32_ieee(table) == table_crc;

    struct Entry {
        uint32_t tag, offset, crc;
    };
    std::vector<Entry> entries;
    entries.reserve(out.section_count);
    for (uint32_t s = 0; s < out.section_count; ++s)
        entries.push_back({u32_at(table, s * 20), u32_at(table, s * 20 + 8), u32_at(table, s * 20 + 12)});
    std::vector<Section> sections;
    for (const Entry& e : entries) {
        uint32_t end = uint32_t(file.size);
        for (const Entry& o : entries)
            if (o.offset > e.offset && o.offset < end) end = o.offset;
        if (e.offset > end) fail("Sektionsoffset außerhalb");
        if (crc32_ieee(file.sub(e.offset, end - e.offset)) != e.crc) crc_ok = false;
        sections.push_back(parse_section(file, e.tag, e.offset, end));
        out.node_count += uint32_t(sections.back().nodes.size());
    }
    out.crc_ok = crc_ok;

    const Section* obj = nullptr;
    for (const Section& s : sections)
        if (s.tag == 0xCA5E0103) obj = &s;
    if (!obj) fail("Objektsektion CA5E0103 fehlt");

    Parser p{out, obj->nodes, {}, {}, {}};
    const std::vector<Node>& nodes = obj->nodes;
    // Oberste Ebene der Objektsektion indizieren, dann in Abhängigkeitsfolge lesen.
    uint32_t top[64];
    uint32_t top_tags[64];
    uint32_t ntop = 0;
    for (uint32_t i = 0; i < nodes.size(); i = nodes[i].end) {
        if (ntop == 64) fail("zu viele Knoten auf oberster Ebene");
        top[ntop] = i;
        top_tags[ntop++] = nodes[i].tag;
    }
    auto find_top = [&](uint32_t tag) -> uint32_t {
        for (uint32_t k = 0; k < ntop; ++k)
            if (top_tags[k] == tag) return top[k];
        return UINT32_MAX;
    };
    auto run = [&](uint32_t tag, void (Parser::*fn)(uint32_t)) {
        const uint32_t i = find_top(tag);
        if (i != UINT32_MAX) (p.*fn)(i);
    };
    run(kGrnStrings, &Parser::strings);
    run(kGrnObjectSection, &Parser::objects);
    run(kGrnChannelSection, &Parser::channels);
    run(kGrnSkeletonSection, &Parser::skeleton);
    run(kGrnFormSection, &Parser::form);
    run(kGrnMeshSection, &Parser::meshes);
    run(kGrnTextureSection, &Parser::textures);
    run(kGrnMaterialSection, &Parser::materials);
    run(kGrnModelSection, &Parser::model);
    run(kGrnAnimationSection, &Parser::animation);
    p.resolve();
    return out;
}

namespace {

template <class T>
size_t heap_of(const std::vector<T>& v) {
    return v.capacity() * sizeof(T);
}

size_t heap_of(const GrnMesh& m) {
    size_t n = heap_of(m.positions) + heap_of(m.normals) + heap_of(m.tex_coord_sets) + heap_of(m.weight_start) +
               heap_of(m.weights) + heap_of(m.triangles) + heap_of(m.bones);
    for (const std::vector<Vec3>& set : m.tex_coord_sets) n += heap_of(set);
    return n;
}

}  // namespace

size_t memory_bytes(const GrnFile& g) {
    size_t n = sizeof(GrnFile) + heap_of(g.strings) + heap_of(g.objects) + heap_of(g.channels) + heap_of(g.skeleton) +
               heap_of(g.meshes) + heap_of(g.textures) + heap_of(g.materials) + heap_of(g.passes) +
               heap_of(g.animation.tracks);
    for (const GrnMesh& m : g.meshes) n += heap_of(m);
    for (const GrnTexture& t : g.textures) n += heap_of(t.payload);
    for (const GrnPass& p : g.passes) n += heap_of(p.triangles);
    for (const GrnTrack& t : g.animation.tracks)
        for (const GrnCurve* c : {&t.translation, &t.rotation, &t.scale_shear})
            n += heap_of(c->times) + heap_of(c->values);
    return n;
}

}  // namespace sacred
