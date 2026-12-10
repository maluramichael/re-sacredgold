#pragma once
// Gemeinsames der Karten (docs/module-hud.md "Karten"): was sie zeigen (MapScene), ihre Texturen aus texture.pak und
// der Boden der Übersichtskarte mit Kriegsnebel, Quests und Kreaturen (die "Lupe" des Originals, 0x6CCBD0), den auch
// die Weltkarte beim Halten der linken Taste zeigt.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred {
class Renderer;
class TextureArchive;
class Ui;
namespace game {
class ExploredMap;
class GameSession;
}  // namespace game
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class HudImages;

// Zustand eines Questeintrags auf der Karte.
enum class MapQuestState : uint8_t { Open, Finished, Lost };

struct MapQuest {
    int32_t id = 0;
    int cx = 0, cy = 0;  // Zelle des Questkompasses
    bool main = false;
    MapQuestState state = MapQuestState::Open;
    std::string title;
};

// Punkt einer Kreatur auf der Lupe.
struct MapDot {
    double x = 0, y = 0;  // Welteinheiten
    uint32_t color = 0;
    const char* picture = nullptr;  // Händlerzeiger statt Punkt
};

struct MapName {
    int cx = 0, cy = 0;
    std::string text;
};

// Zeichen eines Orts auf der Lupe (Art 1 bis 4).
struct MapPlace {
    int cx = 0, cy = 0, kind = 0;
};

struct MapScene {
    const game::ExploredMap* explored = nullptr;
    double hero_x = 0, hero_y = 0;
    std::vector<MapQuest> quests;  // alle angenommenen mit einem Ziel, in der Reihenfolge des Betretens
    // Kompassmarken 0 (neueste Hauptquest), 1 (neueste Nebenquest), 2 (Nadel der Weltkarte), Ziele in Welteinheiten.
    struct Marker {
        bool shown = false;
        double x = 0, y = 0;
    };
    std::array<Marker, 3> markers{};
    std::vector<MapDot> dots;
    std::vector<MapName> names;    // Ortsnamen aus SetMapIcon
    std::vector<MapPlace> places;  // Zeichen aus SetMapIcon
    std::string difficulty;
    bool fog_opaque = true;  // Kriegsnebel der Minikarte (EXPLOREMAP)
};

// Aus der laufenden Sitzung. with_dots: auch die Kreaturen (nur wenn eine Lupe zu sehen ist).
MapScene collect_map_scene(const game::GameSession& s, const interact::Interaction* in, double day_minutes,
                           bool with_dots = true);

// Farbe eines Questzeichens (0x4972E0): laufende Hauptquest gelblich, laufende Nebenquest blau, erfüllt grün, sonst
// rot.
uint32_t map_quest_color(const MapQuest& q);

// Bilder der Karten, nach Bedarf in den Renderer geladen; die am längsten unbenutzten gehen wieder.
class MapTextures {
public:
    void set_archive(const TextureArchive* archive) { archive_ = archive; }
    void begin_frame() { ++frame_; }
    // 0, wenn es das Bild nicht gibt.
    TextureId get(Renderer& r, const std::string& name);
    // Nebel eines Sektors, 32 x 32 (wie FOGOFWAR01.TGA): aufgedeckt klar, sonst schwarz bzw. halb schwarz. 0, wenn
    // nichts aufgedeckt ist (dann deckt eine volle Raute).
    TextureId fog(Renderer& r, const game::ExploredMap& map, int sx, int sy, bool opaque);
    void release(Renderer& r);
    size_t size() const { return pictures_.size(); }

private:
    struct Entry {
        TextureId id = 0;
        uint64_t used = 0;
    };
    struct Fog {
        TextureId id = 0;
        std::array<uint8_t, 128> bits{};
        bool opaque = true;
    };
    const TextureArchive* archive_ = nullptr;
    std::map<std::string, Entry> pictures_;
    std::map<int, Fog> fogs_;
    uint64_t frame_ = 0;
};

// Ausschnitt der Lupe.
struct LensView {
    RectF rect;                         // virtuell 1024 x 768, mittig verankert
    double center_x = 0, center_y = 0;  // Pixel der Übersichtskarte (mapdata::lens_pixel) in der Mitte
    int alpha = 255;                    // Boden
    bool fog_opaque = true;             // Einstellung "Kriegsnebel" (EXPLOREMAP)
    float opacity = 1.0f;               // Einblenden der Lupe der Weltkarte
    float zoom = 1.0f;                  // Maßstab von Boden und Nebel, die Zeichen behalten ihre Größe
    Anchor anchor = Anchor::Center;     // woran rect hängt (Minikarte: oben rechts)
};
void draw_lens(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, const LensView& view);

// Strich der Breite w zwischen zwei virtuellen Punkten.
void draw_line(Ui& ui, float x0, float y0, float x1, float y1, float w, Anchor a, uint32_t color);

}  // namespace sacred::hud
