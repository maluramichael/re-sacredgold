#pragma once
// Granny-Modell in der Welt über den Renderer (Held, später Kreaturen): Pose und Skinning auf der CPU mit den
// Funktionen aus engine/model (pose_world, blend_matrix), Projektion in die Schrägansicht der Welt, Zeichnen als
// Dreiecke mit Z-Puffer (nur gegen sich selbst: Statics zeichnen ohne Tiefe darüber oder darunter, je nach
// Reihenfolge der Liste).
//
// Herkunft (OpenSacred docs/re/drawing.md):
//   "Depth": Modelle im eigenen orthografischen Blick ortho(+-267, +-200, -600, 2500), Blick unter atan(1/2) von
//   oben (game/coords.h); "The models' turn": Ausrichtung mit den Zeilen (a, b, 0), (-b, a, 0), (0, 0, 1), die
//   x-Achse des Modells zeigt in Laufrichtung; "The models": Zustände des Originals (Alphatest 0x40 GREATER,
//   Alphamischung, Z-Test und Schreiben LESSEQUAL, linearer Filter; Weltmatrix die Einheit, das Modell steht an
//   seinem Ort); "The models' scale": Eigenmaßstab ModelDesc +0x470; "The models' light": Richtungslicht.
//   Licht (0x62478C bis 0x624825, 0x631B59 bis 0x631C42): ein weißes Richtungslicht entlang (1, -1, -3)/sqrt(11)
//   im Rahmen der Modelle (x rechts, y zum Betrachter, z oben), je Ecke min(1, 0,7 s + max(0, N * L)) mit dem
//   Umgebungsanteil s 0,3 für Figuren (Items.pak +0x2E = 3) und 0,8 für alles andere, bei Tag weiß.
// Rückseiten werden nicht entfernt (docs/module-model.md: 0,6 % der Dreiecke laufen andersherum), der Z-Puffer
// genügt.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/game.h"
#include "gfx/renderer.h"
#include "model/anim.h"
#include "model/grn.h"
#include "model/render.h"
#include "scene/texture_pages.h"

namespace sacred::scene {

class SceneModel {
public:
    SceneModel(GrnFile model, float scale);

    const GrnFile& model() const { return model_; }
    void set_motion(std::shared_ptr<const GrnFile> motion);
    const GrnFile* motion() const { return motion_.get(); }
    float duration() const { return motion_ ? motion_->animation.duration : 0.0f; }
    int bound_bones() const { return binding_.bound; }

    // Pose zur Zeit t (Sekunden, wiederholt) und Skinning.
    void pose(float t);
    // Wie pose, aber die Bewegung mit dem Gewicht weight über die Bewegung from zur Zeit from_time (Überblenden).
    void pose_blend(const std::shared_ptr<const GrnFile>& from, float from_time, float t, float weight);
    // Pose von außen (Zubehör am Träger, Lage am Boden): Weltmatrizen aller Knochen, danach Skinning.
    void pose_from_world(const std::vector<Mat34>& world);
    // Weltmatrizen der letzten Pose und der Ruhelage.
    const std::vector<Mat34>& world() const { return world_; }
    const std::vector<Mat34>& bind_world() const { return bind_world_; }
    // Tiefster Punkt (z in Modelleinheiten) der gezeichneten Netze in der letzten Pose, 0 ohne Netz.
    float lowest_z() const;
    // Zeichnet das Modell mit Fußpunkt (Weltpixel bei Höhe 0) und Höhe in Modelleinheiten, Richtung (a, b) im
    // Modellrahmen. Texturen über lookup (Name -> texture.pak) und pages.
    void draw(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units, double dir_a,
              double dir_b, TextureLookup& lookup, TexturePages& pages);

    // Schatten der Gestalt in der letzten Pose wie cGranny::renderShadow (0x406FF0): ein Punkt h über dem Boden wandert
    // um h/2 nach rechts und h/2 vom Betrachter weg auf die Standhöhe, schwarz mit Alpha 170, jedes Pixel nur einmal je
    // Bild (DepthMode::Once statt Schablone).
    void draw_shadow(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                     double dir_a, double dir_b);
    // Die fünf weichen Punkte (SHADOWDOT) unter Wurzel und Füßen wie 0x407960, die das Original auf einem Stockwerk
    // statt des Schattens der Gestalt zeichnet. size: Items.pak +0x14 des Typs.
    void draw_shadow_dots(Renderer& r, const game::View& v, double foot_wx, double foot_wy, double height_units,
                          double dir_a, double dir_b, float size, TextureLookup& lookup, TexturePages& pages) const;

    // Umgebungsanteil s des Lichts (oben), vor jedem draw zu setzen, weil das Modell geteilt wird.
    static constexpr float kShareFigure = 0.3f, kShareThing = 0.8f;
    float ambient_share = kShareThing;

    // Bildschirmrahmen des letzten draw (für Tests und den Titel).
    float last_x0 = 0, last_y0 = 0, last_x1 = 0, last_y1 = 0;
    uint32_t last_triangles = 0;
    // Knochen "Bip01 Head" im letzten draw (Bildschirmpixel), für die Zeichen über den Köpfen; false ohne ihn.
    bool last_has_head = false;
    float last_head_x = 0, last_head_y = 0;
    // Erweiterung Paket flow: Tiefe über die ganze Welt statt nur gegen sich selbst. Z bekommt den Abstand des
    // Fußpunkts zum Betrachter relativ zur Bildmitte dazu (Weltpixel der Bodenebene in Modelleinheiten, 1/8000),
    // damit sich mehrere Modelle in einem Bild richtig verdecken (Kreaturen nebeneinander). Vorgabe aus: Held
    // allein wie bisher.
    bool world_depth = false;
    // Erweiterung Paket flow: texture.pak-Eintrag aus Items.pak +0x08 des Typs, der gezeichnet wird; gilt für
    // Durchgänge, deren Texturname nicht in texture.pak steht (OpenSacred docs/02 §4: "overridden by the index
    // from Items.pak +0x08", dort community-reported; hier nur als Rückfall, vermutet). -1: keiner.
    int texture_fallback = -1;
    // texture.pak-Nummer, die alle Durchgänge ersetzt (Zubehör und liegende Gegenstände: Textur des Typs,
    // OpenSacred docs/re/drawing.md "The models' effects", 0x44B230). -1: keine.
    int texture_override = -1;
    // Unterlage unter jedem Durchgang (model/item_effect.h): erst sie, dann das Teil ohne Alphatest darüber, beides
    // ohne Rückseiten (wie 0x406510). 0: keine.
    TextureId effect_layer = 0;
    // Art 21 (0x785800): the model once more, additive, this texture three times over it, in this grey. 0: none.
    void set_glow(TextureId layer, uint32_t color) {
        glow_layer_ = layer;
        glow_color_ = color;
    }
    TextureId glow_layer() const { return glow_layer_; }
    uint32_t glow_color() const { return glow_color_; }
    // Gray of the shimmering pieces (shimmer_color): every pass only adds its light, unlit. 0: drawn as usual.
    void set_shimmer(uint32_t gray) { shimmer_ = gray; }

private:
    // Zeichnet die Unterlage eines Durchgangs, dessen Ecken in verts_ stehen, und lässt darin nur die Vorderseiten.
    void draw_effect_layer(Renderer& r, const TexRef& main);
    void draw_glow(Renderer& r, const TexRef& main);
    // Texture of a shimmering pass, made once per texture.pak entry; nullptr without its images.
    const TexRef* shimmer_texture(int index, TextureLookup& lookup, TexturePages& pages);
    TextureId glow_layer_ = 0;
    uint32_t glow_color_ = 0;
    TexRef shimmer_ref_;
    uint32_t shimmer_ = 0;
    GrnFile model_;
    float scale_ = 1;
    int head_bone_ = -1;
    std::shared_ptr<const GrnFile> motion_;
    AnimationBinding binding_;
    // One model serves many creatures, each with its own motion: every binding is built once.
    const AnimationBinding& binding_for(const std::shared_ptr<const GrnFile>& motion);
    std::vector<std::pair<std::shared_ptr<const GrnFile>, AnimationBinding>> bindings_;
    // The positions a pass draws, each once: all a hit frame without pixels needs. Built on first use.
    const std::vector<uint32_t>& pass_positions(size_t pass);
    std::vector<std::vector<uint32_t>> pass_positions_;
    std::shared_ptr<const GrnFile> from_motion_;
    AnimationBinding from_binding_;
    std::vector<Mat34> inverse_bind_, bind_world_, world_;
    std::vector<SkinnedMesh> skinned_;
    std::vector<int> texture_index_;  // je Durchgang texture.pak-Eintrag, -1 keine, -2 offen
    std::vector<Vertex> verts_, under_;
};

}  // namespace sacred::scene
