#pragma once
// Grafik der Menüs im Renderer: Hintergründe aus je 12 Kacheln (zu einem Bild von 1024x768 zusammengesetzt,
// damit beim Skalieren keine Nähte an den Kachelgrenzen entstehen), Wasser- und Himmelstexturen, Ladebilder,
// unscharfe Füllung für die Ränder breiter Bildschirme, Figuren der Heldenwahl. Alles wird beim ersten
// Gebrauch geladen.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "model/raster.h"
#include "platform/row_pool.h"
#include "ui/hero_figures.h"
#include "ui/ui.h"

namespace sacred {

class Vfs;
class Renderer;
class TextureArchive;
class ModelPak;
class TextureLookup;
class ItemTable;

enum Background : int {
    kBgMainSacred,     // GUI_OPTION1..12
    kBgMainUw,         // GUI_UW_OPTION1..12
    kBgCharSacred,     // GUI_CHAR_01..12
    kBgCharUw,         // GUI_UW_CHAR_01..12
    kBgOptionsSacred,  // GUI_OPTION_BACKGROUND00..23 (Zeile, Spalte)
    kBgOptionsUw,      // UW_OPTION_1_01..12
    kBgSavesUw,        // UW_OPTION_01..12 (Fenster der Spielstände)
    kBgCount
};

// Namen der zwölf Kacheln eines Hintergrunds, vier je Zeile von oben links.
std::vector<std::string> background_tiles(int which);
// Setzt zwölf Kacheln zu 1024x768 zusammen (fehlende bleiben durchsichtig). Kachel GUI_UW_OPTION12 wird
// dabei undurchsichtig gemacht (docs/module-ui.md, Abweichungen).
Image assemble_background(const TextureArchive& tex, int which, int* missing = nullptr);
// Verkleinertes, unscharfes Bild für die Ränder (über dunklem Grund gemischt).
Image make_backdrop(const Image& src, int w = 32, int h = 24);
// Wohin das unscharfe Abbild gezeichnet wird: 4:3, mittig, deckt den ganzen Schirm (die 1024x768-Fläche liegt
// darüber, us.place(0, 0, 1024, 768)).
RectF backdrop_rect(const UiScale& us);

class FrontendAssets {
public:
    FrontendAssets(const Vfs& vfs, Renderer& r, const TextureArchive& tex);
    ~FrontendAssets();

    Renderer& renderer() { return r_; }
    UiImages& images() { return images_; }

    struct Picture {
        TextureId tex = 0;
        TextureId backdrop = 0;
        int w = 0, h = 0;
    };
    const Picture& background(int which);
    // Ladebild: underworld wählt LoadingUW0n.bmp, sonst loading<n>.bmp; index 0 oder 1.
    const Picture& loading(bool underworld, int index);
    // Ladebalken aus Sacred.exe (RT_BITMAP 113 gefüllt, 112 leer, ui/loading_bar.h); leeres Bild, wenn die Exe
    // fehlt oder die Ressource nicht lesbar ist.
    const Image& loading_bar(bool full);
    // Bild einer Textur aus texture.pak als Image (leer, wenn sie fehlt), z. B. für die Effekt-Texturen der Menüs.
    Image texture_image(const std::string& name) const;
    // Texturen nach Namen aus texture.pak (Wasser, Himmel), 0 wenn er fehlt.
    TextureId texture(const std::string& name);
    TextureId glow() const { return glow_; }
    TextureId edge() const { return edge_; }
    TextureId corner() const { return corner_; }

    // Figuren der Heldenwahl (gold: Tabelle der Exe, sonst die sechs des ersten Spiels).
    void enable_figures(const ModelPak* models, TextureLookup* textures, const ItemTable* items);
    bool figures_available() const { return models_ != nullptr; }
    // Rendert die Figuren in ein Bild der Höhe target_h (Breite nach FigureCamera::target_aspect) und lädt es
    // hoch; lit sagt je Figur, ob sie im zweiten Licht steht.
    void render_figures(bool gold, double seconds, const std::vector<bool>& lit, int target_h, TextureId* tex,
                        int* tex_w, int* tex_h);
    // Wie render_figures für die gespeicherten Helden der Charakterliste; die Modelle werden neu geladen, wenn sich
    // die Liste ändert.
    void render_saved_figures(const std::vector<FigureDef>& defs, double seconds, const std::vector<bool>& lit,
                              int target_h, TextureId* tex, int* tex_w, int* tex_h);

private:
    Picture upload(const Image& img);
    void render(HeroFigures& f, double seconds, const std::vector<bool>& lit, int target_h, TextureId* tex, int* tex_w,
                int* tex_h);

    const Vfs& vfs_;
    Renderer& r_;
    const TextureArchive& tex_;
    UiImages images_;
    std::map<int, Picture> backgrounds_;
    std::map<int, Picture> loading_;
    Image bar_[2];
    bool bar_tried_ = false;
    std::map<std::string, TextureId> named_;
    TextureId glow_ = 0, edge_ = 0, corner_ = 0;
    const ModelPak* models_ = nullptr;
    TextureLookup* lookup_ = nullptr;
    const ItemTable* items_ = nullptr;
    std::unique_ptr<HeroFigures> figures_[2];
    std::unique_ptr<HeroFigures> saved_;
    RenderTarget rt_;
    std::unique_ptr<RowPool> pool_;
    TextureId figures_tex_ = 0;
    int rt_w_ = 0, rt_h_ = 0;
};

}  // namespace sacred
