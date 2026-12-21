#include "ui/frontend_assets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <stdexcept>

#include "assets/pe_resource.h"
#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/renderer.h"
#include "ui/bmp.h"

namespace sacred {

std::vector<std::string> background_tiles(int which) {
    std::vector<std::string> out;
    char buf[64];
    for (int i = 0; i < 12; ++i) {
        switch (which) {
            case kBgMainSacred:
                std::snprintf(buf, sizeof(buf), "GUI_OPTION%d.TGA", i + 1);
                break;
            case kBgMainUw:
                std::snprintf(buf, sizeof(buf), "GUI_UW_OPTION%d.TGA", i + 1);
                break;
            case kBgCharSacred:
                std::snprintf(buf, sizeof(buf), "GUI_CHAR_%02d.TGA", i + 1);
                break;
            case kBgCharUw:
                std::snprintf(buf, sizeof(buf), "GUI_UW_CHAR_%02d.TGA", i + 1);
                break;
            case kBgOptionsSacred:
                std::snprintf(buf, sizeof(buf), "GUI_OPTION_BACKGROUND%d%d.TGA", i / 4, i % 4);
                break;
            case kBgSavesUw:
                std::snprintf(buf, sizeof(buf), "UW_OPTION_%02d.TGA", i + 1);
                break;
            default:
                std::snprintf(buf, sizeof(buf), "UW_OPTION_1_%02d.TGA", i + 1);
                break;
        }
        out.push_back(buf);
    }
    return out;
}

Image assemble_background(const TextureArchive& tex, int which, int* missing) {
    Image out(1024, 768, 0);
    int miss = 0;
    const std::vector<std::string> names = background_tiles(which);
    for (int i = 0; i < 12; ++i) {
        const int idx = tex.find(names[size_t(i)]);
        if (idx < 0) {
            ++miss;
            continue;
        }
        Image tile = tex.decode(uint32_t(idx));
        // Kachel GUI_UW_OPTION12.TGA (Satz 347) ist fast ganz durchscheinend (Alpha 195 bis 255 auf ihrem
        // Körper, belegt in tests/test_ui.cpp); das Wasser schiene durch die Felsen. Wie OpenSacred (docs/02
        // §3.1, Gemeinschaftsfix "Main Menu Graphics FIX") wird Alpha mit 255/195 gestreckt, Abweichung.
        if (which == kBgMainUw && i == 11)
            for (uint32_t& p : tile.pixels) {
                uint32_t a = (p >> 24) * 255 / 195;
                if (a > 255) a = 255;
                p = a << 24 | (p & 0x00ffffffu);
            }
        const int ox = (i % 4) * 256, oy = (i / 4) * 256;
        for (int y = 0; y < tile.height && oy + y < 768; ++y)
            for (int x = 0; x < tile.width && ox + x < 1024; ++x) out.at(ox + x, oy + y) = tile.at(x, y);
    }
    if (missing) *missing = miss;
    return out;
}

Image make_backdrop(const Image& src, int w, int h) {
    Image out(w, h);
    if (src.empty()) return out;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int x0 = x * src.width / w, x1 = (x + 1) * src.width / w;
            const int y0 = y * src.height / h, y1 = (y + 1) * src.height / h;
            double r = 0, g = 0, b = 0;
            int n = 0;
            for (int yy = y0; yy < y1; yy += 2)
                for (int xx = x0; xx < x1; xx += 2) {
                    const uint32_t p = src.at(xx, yy);
                    const double a = double(p >> 24) / 255.0;
                    // Über dunklem Blaugrau (Farbe des Wassers im Schatten), eigene Festlegung.
                    r += ((p >> 16) & 255) * a + 16 * (1 - a);
                    g += ((p >> 8) & 255) * a + 24 * (1 - a);
                    b += (p & 255) * a + 32 * (1 - a);
                    ++n;
                }
            if (n == 0) n = 1;
            out.at(x, y) = 0xff000000u | uint32_t(r / n) << 16 | uint32_t(g / n) << 8 | uint32_t(b / n);
        }
    return out;
}

RectF backdrop_rect(const UiScale& us) {
    const float cover = (std::max)(float(us.screen_w) / 1024.0f, float(us.screen_h) / 768.0f);
    return RectF{(float(us.screen_w) - 1024 * cover) / 2, (float(us.screen_h) - 768 * cover) / 2, 1024 * cover,
                 768 * cover};
}

FrontendAssets::FrontendAssets(const Vfs& vfs, Renderer& r, const TextureArchive& tex) : vfs_(vfs), r_(r), tex_(tex) {
    if (!images_.load(tex_, r_)) log_line("Menü: Interface-Atlanten fehlen teilweise");
    glow_ = r_.create_texture(make_soft_rect(64, 32, 0.9f));
    // Schatten am Rand des 4:3-Bildes: waagerechter Verlauf von voll (links) nach durchsichtig (rechts).
    Image e(64, 4);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 64; ++x) {
            const float t = 1.0f - (float(x) + 0.5f) / 64.0f;
            e.at(x, y) = round_u8(t * t * 255.0f) << 24;
        }
    edge_ = r_.create_texture(e);
    // Ecke des Schattens: derselbe Verlauf rund um die Ecke des 4:3-Bildes (Ursprung links oben), sonst bricht der
    // Schatten dort ab, wenn beide Achsen Rand haben (Oberflächenfaktor gedeckelt).
    Image c(64, 64);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const float d = std::sqrt((float(x) + 0.5f) * (float(x) + 0.5f) + (float(y) + 0.5f) * (float(y) + 0.5f));
            const float t = (std::max)(0.0f, 1.0f - d / 64.0f);
            c.at(x, y) = round_u8(t * t * 255.0f) << 24;
        }
    corner_ = r_.create_texture(c);
}

FrontendAssets::~FrontendAssets() = default;

FrontendAssets::Picture FrontendAssets::upload(const Image& img) {
    Picture p;
    p.tex = r_.create_texture(img);
    p.backdrop = r_.create_texture(make_backdrop(img));
    p.w = img.width;
    p.h = img.height;
    return p;
}

const FrontendAssets::Picture& FrontendAssets::background(int which) {
    auto it = backgrounds_.find(which);
    if (it != backgrounds_.end()) return it->second;
    int missing = 0;
    const Image img = assemble_background(tex_, which, &missing);
    if (missing) log_line("Menü: Hintergrund %d: %d von 12 Kacheln fehlen", which, missing);
    return backgrounds_[which] = upload(img);
}

const FrontendAssets::Picture& FrontendAssets::loading(bool underworld, int index) {
    // Bild 2: PAK/loadgame.bmp (Medaillon auf Schwarz), das Bild des Originals 2.28 beim neuen Spiel in beiden
    // Feldzügen (Videos VRN2OlSrp4s und OyTUQk1ebq0, docs/module-ui.md); 0 und 1 die übrigen Ladebilder.
    const int key = index == 2 ? 4 : (underworld ? 2 : 0) + (index & 1);
    auto it = loading_.find(key);
    if (it != loading_.end()) return it->second;
    char name[64];
    if (index == 2)
        std::snprintf(name, sizeof(name), "PAK/loadgame.bmp");
    else if (underworld)
        std::snprintf(name, sizeof(name), "PAK/LoadingUW%02d.bmp", index & 1);
    else
        std::snprintf(name, sizeof(name), "PAK/loading%d.bmp", index & 1);
    Picture p;
    try {
        p = upload(load_bmp(vfs_.require(name)));
    } catch (const std::exception& e) {
        log_line("Menü: %s", e.what());
    }
    return loading_[key] = p;
}

const Image& FrontendAssets::loading_bar(bool full) {
    if (!bar_tried_) {
        bar_tried_ = true;
        // Die Exe gehört zur geprüften GOG-Fassung (installer.md) und wird nur als Datei gelesen, nie geladen.
        const std::string exe = vfs_.find("Sacred.exe");
        try {
            if (exe.empty()) throw std::runtime_error("Sacred.exe fehlt");
            const std::vector<uint8_t> pe = read_file(exe);
            const ByteView v(pe.data(), pe.size());
            for (int i = 0; i < 2; ++i) {
                const std::vector<uint8_t> bmp = pe_bitmap_file(v, i ? 113 : 112);
                if (!bmp.empty()) bar_[i] = decode_bmp(ByteView(bmp.data(), bmp.size()));
            }
        } catch (const std::exception& e) {
            log_line("Menü: Ladebalken: %s", e.what());
        }
    }
    return bar_[full ? 1 : 0];
}

Image FrontendAssets::texture_image(const std::string& name) const {
    const int i = tex_.find(name);
    if (i < 0) {
        log_line("Menü: Textur %s fehlt", name.c_str());
        return Image();
    }
    return tex_.decode(uint32_t(i));
}

TextureId FrontendAssets::texture(const std::string& name) {
    auto it = named_.find(name);
    if (it != named_.end()) return it->second;
    const int i = tex_.find(name);
    TextureId id = 0;
    if (i >= 0) id = r_.create_texture(tex_.decode(uint32_t(i)));
    if (!id) log_line("Menü: Textur %s fehlt", name.c_str());
    return named_[name] = id;
}

void FrontendAssets::enable_figures(const ModelPak* models, TextureLookup* textures, const ItemTable* items) {
    models_ = models;
    lookup_ = textures;
    items_ = items;
}

void FrontendAssets::render_figures(bool gold, double seconds, const std::vector<bool>& lit, int target_h,
                                    TextureId* tex, int* tex_w, int* tex_h) {
    *tex = 0;
    if (!models_ || !lookup_ || !items_) return;
    std::unique_ptr<HeroFigures>& f = figures_[gold ? 1 : 0];
    if (!f) f = std::make_unique<HeroFigures>(*models_, *lookup_, *items_, gold ? figures_gold() : figures_sacred());
    render(*f, seconds, lit, target_h, tex, tex_w, tex_h);
}

void FrontendAssets::render_saved_figures(const std::vector<FigureDef>& defs, double seconds,
                                          const std::vector<bool>& lit, int target_h, TextureId* tex, int* tex_w,
                                          int* tex_h) {
    *tex = 0;
    if (!models_ || !lookup_ || !items_) return;
    bool same = saved_ && saved_->defs().size() == defs.size();
    for (size_t i = 0; same && i < defs.size(); ++i) {
        const FigureDef& a = saved_->defs()[i];
        same = a.hero_class == defs[i].hero_class && a.outfit == defs[i].outfit &&
               a.motion_slot == defs[i].motion_slot && a.position.x == defs[i].position.x;
    }
    if (!same) saved_ = std::make_unique<HeroFigures>(*models_, *lookup_, *items_, defs);
    render(*saved_, seconds, lit, target_h, tex, tex_w, tex_h);
}

void FrontendAssets::render(HeroFigures& f, double seconds, const std::vector<bool>& lit, int target_h, TextureId* tex,
                            int* tex_w, int* tex_h) {
    const int h = target_h < 64 ? 64 : target_h;
    const int w = int(std::lround(float(h) * FigureCamera::target_aspect()));
    if (w != rt_w_ || h != rt_h_) {
        rt_.resize(w, h);
        if (figures_tex_) r_.destroy_texture(figures_tex_);
        figures_tex_ = 0;
        rt_w_ = w;
        rt_h_ = h;
    }
    f.update(seconds);
    // Mehrere Fäden teilen sich die Zeilen (Software-Rasterer, bis 1080 Zeilen mit 8 Figuren, ein Faden brauchte
    // 55 ms): jeder löscht und zeichnet seine, das Bild bleibt Pixel für Pixel gleich. Die erste Zeichnung einer
    // Gruppe läuft allein, weil sie den Texturspeicher füllt (TextureLookup ist nicht fadensicher).
    if (!pool_) pool_ = std::make_unique<RowPool>((std::min)(processor_count(), 8));
    if (f.warm() && pool_->slots() > 1) {
        pool_->run([&](int start, int step) {
            rt_.clear_rows(0, start, step);
            f.render(rt_, lit, start, step);
        });
    } else {
        rt_.clear(0);
        f.render(rt_, lit);
    }
    if (!figures_tex_)
        figures_tex_ = r_.create_texture(rt_.color);
    else
        r_.update_texture(figures_tex_, rt_.color);
    *tex = figures_tex_;
    *tex_w = w;
    *tex_h = h;
}

}  // namespace sacred
