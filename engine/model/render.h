#pragma once
// Modell zeichnen: Texturen nach Namen aus texture.pak, Skinning auf der CPU, Ausgabe über raster.h.
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "assets/texture_set.h"
#include "model/anim.h"
#include "model/grn.h"
#include "model/raster.h"

namespace sacred {

// Sucht die Textur eines Granny-Materials so, wie das Spiel sie bindet: "<Name>.TGA" ohne Rücksicht auf
// Groß-/Kleinschreibung, bei mehreren Einträgen gleichen Namens der letzte (openheilig formats/granny-grn.md,
// "From the texture name to the pak entry", finding 1258; OpenSacred docs/02 §4.5 "Textures").
// Archive, die später hinzukommen, überdecken frühere (vermutet für texture03.pak, keine Überschneidung).
class TextureLookup {
public:
    void add_archive(const TextureArchive* archive);
    // Eintrag (Archiv, Index) zum Texturnamen ohne Endung; false, wenn keiner.
    bool locate(const std::string& name, size_t* archive, uint32_t* index) const;
    bool contains(const std::string& name) const { return locate(name, nullptr, nullptr); }
    // Wie locate, aber als fortlaufende Nummer über alle Archive (assets/texture_set.h).
    bool locate_index(const std::string& name, uint32_t* index) const;
    // Entpacktes Bild (zwischengespeichert), nullptr wenn der Name fehlt oder das Bild leer ist.
    const Image* get(const std::string& name);
    void clear_cache() { cache_.clear(); }
    // Bild des Eintrags mit der fortlaufenden Nummer index (die Items.pak +0x08 nennt). nullptr, wenn außerhalb
    // oder leer.
    const Image* get_by_index(uint32_t index);

private:
    TextureSet set_;
    std::map<std::string, std::pair<size_t, uint32_t>> index_;  // "NAME.TGA" -> (Archiv, Eintrag)
    std::map<std::string, Image> cache_;
};

struct Camera {
    Vec3 eye{100, 0, 0}, target{0, 0, 0}, up{0, 0, 1};
    float fov_y = 0.7f;  // Bogenmaß
    float near_z = 1.0f;
    // Welt (Modellraum, Z oben) -> Kameraraum (X rechts, Y oben, Blick entlang -Z).
    Mat34 view() const;
};

struct DrawOptions {
    // Licht nach OpenSacred docs/re/drawing.md "The models' light": gerichtetes weißes Licht entlang
    // (1, -1, -3)/sqrt(11) im Bildraum (von links, vom Betrachter, von oben), Umgebungsanteil 0,8 (Kreaturen 0,3)
    // mal Material-Umgebung 0,7, Material-Streulicht 1.
    float ambient = 0.56f;
    bool lighting = true;
    bool draw_color_passes = false;  // Durchgänge mit reinem Farbmaterial (Hilfsgeometrie) mitzeichnen
    bool skeleton = false;           // Knochen als Linien
    uint8_t alpha_ref = 0x40;        // Alphatest wie die Sprites des Spiels (OpenSacred docs/re/drawing.md)
};

struct DrawStats {
    uint32_t passes = 0, triangles = 0, pixels = 0, missing_textures = 0;
};

// Gehäutete Ecken eines Netzes.
struct SkinnedMesh {
    std::vector<Vec3> positions;
    std::vector<Mat34> matrices;  // gemischte Matrix je Position (für Normalen)
};

// Skinning aller Netze zu einer Pose (world: Weltmatrix je Knochen), gemeinsam für ModelInstance und
// scene::SceneModel. out bekommt je Netz einen Eintrag.
void skin_meshes(const GrnFile& model, const std::vector<Mat34>& inverse_bind, const std::vector<Mat34>& world,
                 std::vector<SkinnedMesh>& out);

// Ein Modell mit optional gebundener Bewegung, Pose und gehäuteten Ecken.
class ModelInstance {
public:
    // scale: Eigenmaßstab aus ModelDesc +0x470 (wirkt auf Positionen und Verschiebungen).
    explicit ModelInstance(GrnFile model, float scale = 1.0f);

    const GrnFile& model() const { return model_; }
    float scale() const { return scale_; }

    void set_animation(std::shared_ptr<const GrnFile> motion);
    void clear_animation();
    const GrnFile* motion() const { return motion_.get(); }
    const AnimationBinding& binding() const { return binding_; }
    float duration() const { return motion_ ? motion_->animation.duration : 0.0f; }

    // Pose zur Zeit t (Sekunden, wiederholt über die Dauer) und Skinning aller Netze.
    void update(float time);
    const std::vector<Mat34>& world() const { return world_; }
    // Pose von außen (Zubehör am Träger, model/equipment.h): Weltmatrizen aller Knochen, danach Skinning.
    void pose_from_world(const std::vector<Mat34>& world);
    const std::vector<Mat34>& bind_world() const { return bind_world_; }
    // Bild für Durchgänge, deren Texturname nicht in texture.pak steht (Items.pak +0x08 des Typs); nullptr: keins.
    void set_texture_image(const Image* img) { texture_image_ = img; }
    // Bild, das alle texturierten Durchgänge ersetzt (Zubehör: Textur des Typs, model/outfit.h); nullptr: keins.
    void set_texture_override(const Image* img) { texture_override_ = img; }

    // Hülle der Ruhelage über alle gezeichneten Netze (bei Modellen ohne Netz über die Knochen).
    Vec3 bounds_min() const { return bmin_; }
    Vec3 bounds_max() const { return bmax_; }
    // Hülle der aktuellen Pose (nach update) über alle Positionen, die gezeichnete Durchgänge benutzen.
    // false, wenn kein Netz gezeichnet wird.
    bool posed_bounds(Vec3* min, Vec3* max) const;

    DrawStats draw(RenderTarget& rt, const Camera& cam, TextureLookup& textures, const DrawOptions& opt) const;

private:
    GrnFile model_;
    float scale_ = 1.0f;
    std::shared_ptr<const GrnFile> motion_;
    AnimationBinding binding_;
    std::vector<Mat34> inverse_bind_;
    std::vector<Mat34> bind_world_;
    const Image* texture_image_ = nullptr;
    const Image* texture_override_ = nullptr;
    std::vector<Mat34> world_;
    std::vector<SkinnedMesh> skinned_;
    std::vector<std::vector<uint32_t>> used_;  // je Netz die Positionen, die gezeichnete Durchgänge benutzen
    Vec3 bmin_, bmax_;
};

// Weltmatrizen gehäutet: Matrix je lokalem Knochen eines Netzes = Welt(Knochen) * Ruhelage(Knochen)^-1.
// Position p eines Netzes: Summe w_i * M_i * p (Gewichte aus GrnMesh, starre Netze folgen bones[0]).
Mat34 blend_matrix(const GrnMesh& mesh, uint32_t position, const std::vector<Mat34>& skin);

}  // namespace sacred
