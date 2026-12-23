#pragma once
// Autopilot und Schaufenster in sacred.exe (flow/autopilot.h, docs/durchspielen.md, re-playbook Handbuch Abschnitte 30
// und 31): liest die Schalter, zeigt dem Autopiloten die Sitzung, schreibt den Bericht und zeichnet die Einblendung.
//   -autopilot                    kopflos im Zeitraffer, ein Lauf, dann Ende (Code 0, 2, 3, 4: AutopilotResult)
//   -showcase                     derselbe Lauf sichtbar im Fenster
//   -showcase-window x,y,b,h      Kachel (Außenmaß in echten Pixeln)
//   -showcase-speed n|max         Tempo 1 bis 128 oder ungebremst; im Fenster schalten + und - (flow/showcase.h)
//   -showcase-sound               Ton an, nur bei Tempo 1 und dann ohne Tempotasten
//   -showcase-hold                Fenster am Ende offen lassen (sonst nach 10 s Ende)
//   -routes <ordner>              Routen (Vorgabe tests/playthrough des Repos, sonst playthrough neben der Exe)
//   -autopilot-out <ordner>       Bericht, Log, Spielstände, Bilder (Vorgabe ../autopilot, im Schaufenster ../showcase)
//   -autopilot-seed <n>           Startwert des Zufalls (Vorgabe 1), um die Routen gegen anderes Würfeln zu prüfen
//   -autopilot-class <n>          Klasse des Helden (1 Seraphim, 2 Gladiator, 3 Kampfmagier, 4 Dunkelelfe, 5 Waldelfe,
//                                 6 Vampirin, 8 Zwerg, 9 Dämonin; Vorgabe 1), Routen aus tests/playthrough/klasse<n>
//   SACRED_PLAY_TO=<abschnitt>    nach diesem Abschnitt aufhören
// Beide lesen und schreiben keine sacred.ini, sehen keine Spielstände des Originals und schreiben in einen eigenen
// Ordner, der bei jedem Lauf geleert wird.
#include "platform/os.h"

#include <cstdio>
#include <functional>
#include <memory>
#include <string>

#include "flow/autopilot.h"
#include "flow/flow.h"
#include "game/game.h"

namespace sacred {

class CombatView;
class InteractView;
class Renderer;
class Ui;
namespace hud {
class Hud;
}
namespace scene {
class ActorScene;
}

struct AutopilotOptions {
    bool on = false;
    bool showcase = false;
    bool sound = false;
    bool hold = false;
    int speed = 1;  // 1 bis 128, flow::kShowcaseUnlocked
    bool tiled = false;
    RECT tile = {};
    std::string routes, out;
    std::string from;           // -autopilot-from: bei diesem Abschnitt mit dem Stand aus <out>/snap einsteigen
    std::string record;         // -showcase-record: Video des Laufs (record_play.h), nicht im Schaufenster
    double record_tempo = 1.0;  // -showcase-speed: Logikschritte je Videobild (ab 1.0)
    uint32_t seed = 1;          // Startwert des Zufalls der Sitzung (SessionConfig::seed)
    int hero_class = 1;  // Klasse des Helden (Nummern wie -class), bestimmt Heldenwahl und Routen (flow::load_routes)
};
constexpr int kFromSlot = 8;  // Spielstandplatz, in den -autopilot-from seinen Stand legt
// Liest die Kommandozeile; wirft std::runtime_error bei einem falschen Wert.
AutopilotOptions autopilot_options();

// Teile der Spielsitzung, die der Autopilot sehen darf.
struct ShellParts {
    const flow::SessionFlow* flow = nullptr;
    const std::unique_ptr<game::GameSession>* session = nullptr;
    const std::unique_ptr<interact::Interaction>* interaction = nullptr;
    const game::View* view = nullptr;
    const std::unique_ptr<scene::ActorScene>* actors = nullptr;
    const std::unique_ptr<Renderer>* renderer = nullptr;
    const InteractView* interact_view = nullptr;
    const CombatView* combat_view = nullptr;
    const hud::Hud* hud = nullptr;
    std::function<bool(const std::string&, float&, float&)> target;
    std::function<bool(float, float)> over_pages;  // Punkt auf Reitern oder Sortierknopf des Inventars
    std::function<bool(float, float)> over_bar;    // point on the bar or the portrait of the HUD
};

class AutopilotHost final : public flow::AutopilotView {
public:
    // Legt den Ausgabeordner an, leert ihn, öffnet dort Log und Bericht und liest die Routen (wirft bei Fehlern).
    AutopilotHost(const AutopilotOptions& opt, ShellParts parts);
    ~AutopilotHost() override;
    AutopilotHost(const AutopilotHost&) = delete;
    AutopilotHost& operator=(const AutopilotHost&) = delete;

    const AutopilotOptions& options() const { return opt_; }
    std::string save_dir() const;
    std::string no_originals_dir() const;
    flow::Autopilot& pilot() { return *pilot_; }
    // Einblendung (nur Schaufenster), zwischen begin_frame und end_frame; speed: Tempo (flow/showcase.h).
    void draw_overlay(Ui& ui, int speed) const;

    // flow::AutopilotView
    flow::State state() const override;
    game::GameSession* session() override;
    const interact::Interaction* interaction() override;
    const game::View& camera() const override;
    void section_begins(const std::string& name) override;
    int width() const override;
    int height() const override;
    bool target(const std::string& name, float& x, float& y) override;
    bool over_pages(float x, float y) const override;
    bool over_bar(float x, float y) const override;
    flow::AutopilotPick pick(float x, float y) override;
    const std::vector<scene::ActorHit>& hits() override;
    bool item_label(uint32_t object, float& x, float& y) override;
    bool dialog_point(int button, float& x, float& y) override;
    bool inventory_open() const override;
    bool showing_attributes() const override;
    bool learning_skill() const override;

private:
    AutopilotOptions opt_;
    ShellParts parts_;
    FILE* report_ = nullptr;
    std::unique_ptr<flow::Autopilot> pilot_;
    std::vector<scene::ActorHit> none_;
};

}  // namespace sacred
