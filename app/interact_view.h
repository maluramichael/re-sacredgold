#pragma once
// Darstellung der Interaktion im Spiel (Paket interact, docs/module-interact.md): Treffertest des Mauszeigers auf
// Kreaturen, Behälter, Türen und liegende Gegenstände (Rahmen der gezeichneten Modelle, sonst die Zelle), Name
// unter dem Zeiger, Dialogsymbol über sprechbereiten Kreaturen, Dialogfenster mit Sprecher, Text und Knöpfen,
// Meldungszeilen und Sprechblasen, Gold und Gegenstände der Ablage. Liest den Zustand von interact::Interaction
// und gibt Klicks dorthin.
//
// Dialog window after OpenSacred docs/re/netscript.md "The window's layout": 640 wide, text 624 wide and justified,
// lines 25 apart, name in 0xFFFFFFFF, text white, buttons green and yellow under the pointer, button row spread
// evenly, background black with alpha 0x9F, centred on (512, 384). Frame pieces 21, 34 and 55 are drawn as in
// InteractView::draw_window. Own decision: no portrait.
#include <cstdint>
#include <string>
#include <vector>

#include "game/game.h"
#include "hud/hud_images.h"
#include "interact/interaction.h"
#include "rules/item_sets.h"
#include "rules/loot_filter.h"
#include "scene/actor_scene.h"
#include "ui/ui.h"

namespace sacred {

struct InteractHover {
    scene::ActorHit::Kind kind = scene::ActorHit::Hero;  // Hero = nichts
    uint32_t id = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool valid() const { return kind != scene::ActorHit::Hero; }
};

class InteractView {
public:
    // Bilder der Zeichen über den Köpfen; ohne sie bleiben die Zeichen weg.
    void set_images(const hud::HudImages* images) { images_ = images; }
    // Ziel unter dem Bildschirmpunkt: der zuletzt gezeichnete Rahmen, der ihn enthält (vorderstes Modell), nur
    // Kreaturen mit Dialog und benutzbare Objekte; sonst eine solche Kreatur oder ein solches Objekt in der Zelle
    // cell (falls gültig).
    // Rangfolge der Exe (0x626C50, Tabellen 0x95F934 und 0x95F944): ein Gegner unter dem Zeiger (foe) geht Gegenständen
    // und allem anderen vor, mit gehaltener Alt-Taste (items_first) gehen die Gegenstände vor ihm. Nichts heißt dann:
    // der Klick gehört dem Gegner.
    InteractHover pick(const interact::Interaction& in, game::GameSession& s, const std::vector<scene::ActorHit>& hits,
                       float mx, float my, const game::CellPos* cell, uint32_t foe, bool items_first) const;
    // Klick auf das Ziel; false, wenn es nichts zu tun gab.
    bool click(interact::Interaction& in, const InteractHover& h) const;

    // Was zur Welt gehört (Schilder der Gegenstände, Zeichen über den Köpfen, Name unter dem Zeiger): vor der
    // Spieloberfläche aufrufen, damit Inventar, Händler und Questbuch darüber liegen.
    // Liegende Gegenstände tragen ihren Namen am Boden (eigene Festlegung, wie das Original mit gehaltener Alt-Taste);
    // die Schilder sind zugleich Trefferflächen der Gegenstände (Rang wie der Gegenstand selbst).
    void world(Ui& ui, interact::Interaction& in, game::GameSession& s, const game::View& view,
               const std::vector<scene::ActorHit>& hits, const InteractHover& hover, const UiInput& input);
    // Über der Oberfläche: Meldungen, Sprechblasen und das Dialogfenster mit seinen Knöpfen. Gibt true zurück, wenn
    // ein Druck auf das Fenster fiel.
    bool frame(Ui& ui, interact::Interaction& in, game::GameSession& s, const std::vector<scene::ActorHit>& hits,
               const UiInput& input);
    // Lootfilter für die Schilder (Karte 3348, rules/loot_filter.h): in jedem Bild vor world() setzen. Er ändert nur,
    // wie die Schilder aussehen, nie, was sie treffen.
    void set_loot_filter(const rules::LootFilterState& s) { loot_ = rules::LootFilter(s); }
    // Bildpunkte des zuletzt Gezeichneten (Autopilot): Mitte des Knopfs (ohne Knöpfe: des Fensters) und Mitte des
    // Schilds eines liegenden Gegenstands.
    bool dialog_open() const { return window_box_.w > 0; }
    bool dialog_point(int button, float& x, float& y) const;
    bool label_point(uint32_t object, float& x, float& y) const;

private:
    struct ItemLabel {
        uint32_t id = 0;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    std::vector<ItemLabel> labels_;
    std::vector<RectF> buttons_;  // Knöpfe des Fensters auf dem Bildschirm
    RectF window_box_{};          // das Fenster selbst, w = 0 ohne
    const hud::HudImages* images_ = nullptr;
    double time_ = 0;  // Takt des Pulsierens
    rules::LootFilter loot_;
    rules::SetIndex sets_;                 // Setteile für die Stufe im Lootfilter, einmal je Spieldaten gebaut
    const GameData* sets_data_ = nullptr;  // die Daten, aus denen sets_ stammt
    rules::LootShow loot_show(const interact::GroundItem& g, game::GameSession& s);
    void draw_window(Ui& ui, interact::Interaction& in, game::GameSession& s, const UiInput& input, bool* used);
    void draw_label(Ui& ui, const std::string& s, float sx, float sy, uint32_t color, float size);
};

}  // namespace sacred
