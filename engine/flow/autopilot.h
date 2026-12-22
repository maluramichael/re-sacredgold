#pragma once
// Autopilot (sacred.exe -autopilot, docs/durchspielen.md): spielt vom Programmstart an in einem Lauf, nur mit dem, was
// ein Spieler hat. Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich
// Maus und Tasten zurück (ScriptFrame ohne dessen Spielbefehle). Die eine Hilfe ist die Unverwundbarkeit der Route
// ("protect on"): jeder Treffer, den sie abfängt, wird gezählt. Der Weg steht je Abschnitt in
// tests/playthrough/NN_name.route und wird zur Laufzeit gelesen. Ablauf deterministisch: er zählt Bilder, keine Uhr.
//
// Befehle der Route (eine je Zeile, '#' Kommentar), mehr kann sie nicht:
//   step S<n> [Text]        Schritt aus docs/plan.md für Anzeige und Fortschritt
//   limit <s>               Zeitgrenze des Abschnitts (Ablaufzeit in Sekunden, Vorgabe 300)
//   await <Zustand> [skip]  warten auf logos, menu, loading, movie, game, gamemenu; skip: Filme mit Esc überspringen
//   click <Ziel>            Linksklick auf ein Ziel der Oberfläche (app/game_shell.cpp locate)
//   hero <n>                Linksklick auf Figur n der Heldenwahl; "hero class": die Figur der gewählten Klasse
//                           (-autopilot-class)
//   key <Taste>             esc, enter, space, i, c
//   type <Text>             Text tippen
//   answer <n>              Knopf n des offenen Fensters anklicken
//   close                   alle Fenster mit ihrem ersten Knopf schließen
//   talk <Name>             zur Kreatur des Namens gehen und sie anklicken, bis ihr Fenster offen ist
//   touch <Name>            zur Kreatur gehen und sie einmal anklicken, ohne auf ein Fenster zu warten
//   open <cx> <cy>          den Behälter in der Zelle anklicken, bis er geleert ist
//   walk <cx> <cy> [r]      auf den Boden klicken, bis der Held höchstens r Zellen entfernt ist (Vorgabe 1)
//   march <cx> <cy> [r]     weit entferntes Ziel: Weg über die ganze Karte planen (flow/autopilot_march.h) und ihn
//   march <Name> [r]        wie "walk" abklicken, bis r Zellen vor der Zelle bzw. der Figur (Vorgabe 3 bzw. 4)
//   march <Name> <r> floor  dasselbe, aber auch auf dem Stockwerk der Figur (Treppen, Obergeschoss)
//   gate <cx> <cy> <zx> <zy>  auf die Zelle eines Tors klicken, bis der Held bei der Zielstelle steht oder (Teleport)
//                           mit einem Sprung um mehr als 30 Zellen woanders ankommt
//   gate <Name> <zx> <zy>   dasselbe für ein benanntes Objekt (Teleporter eines Skripts)
//   hunt <cx> <cy> <r>      hingehen und jede angreifbare Kreatur bis r Zellen um die Stelle bekämpfen
//   loot <r>                liegende Gegenstände bis r Zellen um den Helden anklicken
//   equip                   Inventar öffnen und einen Gegenstand aus dem Rucksack anlegen (schließen: key i)
//   wait <s>                nichts tun
//   shot <Name>             Bild der Wegmarke speichern
//   protect on|off          Unverwundbarkeit (die einzige Hilfe, gezählt)
//   remember / compare      Zustand merken bzw. mit dem gemerkten vergleichen (Prüfung von Speichern und Laden)
//   expect quest <n> open|done
//   expect kills <n>        Tötungen in dieser Sitzung
//   expect clear <cx> <cy> <r>   keine angreifbare Kreatur mehr um die Stelle
// Von sich aus, wie ein Spieler nebenbei: Punkte eines Stufenaufstiegs verteilen (in walk, gate, loot, open, touch,
// wenn kein Gegner nahe ist): "+" neben der Bildnisspalte, dann die "+" des Statistikfensters, dann schließen.
//   gap <Text>              ab hier ist ein Scheitern der bekannte Fehler der Engine (Ende mit Code 3); läuft der
//                           Abschnitt doch durch, endet der Lauf mit Code 4, damit die Zeile entfernt wird
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "flow/autopilot_items.h"
#include "flow/flow.h"
#include "flow/script.h"
#include "game/coords.h"
#include "scene/actor_scene.h"

namespace sacred::game {
class GameSession;
struct View;
struct Creature;
}  // namespace sacred::game
namespace sacred::interact {
class Interaction;
}

namespace sacred::flow {

struct RouteStep {
    int line = 0;
    std::string verb;
    std::vector<std::string> args;
    std::string text() const;  // die Zeile, wie sie in der Route steht
};
struct RouteSection {
    std::string name;  // Dateiname ohne .route
    std::vector<RouteStep> steps;
};

// Wirft std::runtime_error (Abschnitt, Zeile, Grund) bei unbekanntem Befehl oder falscher Zahl der Werte.
RouteSection parse_route(const std::string& name, const std::string& text);
// Alle *.route des Ordners nach Namen; wirft, wenn keine da ist. Mit einer anderen Klasse als 1 (Seraphim, Nummern wie
// bei -class): der gemeinsame Programmstart 01_start und danach die Routen aus dem Unterordner klasse<n>.
std::vector<RouteSection> load_routes(const std::string& dir, int hero_class = 1);
// Platz der Klasse in der Heldenwahl (Figur 0 bis 7), -1 für eine Klasse, die es nicht gibt.
int hero_figure_index(int hero_class);

// Kachel des Schaufensters (-showcase-window): Außenmaß in echten Pixeln.
struct Tile {
    int x = 0, y = 0, w = 0, h = 0;
};
// "x,y,breite,höhe"; false, wenn es das nicht ist.
bool parse_tile(const std::string& text, Tile& out);

// Was ein Klick an einem Bildpunkt träfe.
struct AutopilotPick {
    uint32_t creature = 0;  // ansprechbare Kreatur
    uint32_t object = 0;    // benutzbares Objekt (Behälter, Tür, liegender Gegenstand)
    uint32_t enemy = 0;     // angreifbare Kreatur
};

// Was der Autopilot sieht (app/autopilot_host.h setzt es um).
class AutopilotView {
public:
    virtual ~AutopilotView() = default;
    virtual State state() const = 0;
    virtual game::GameSession* session() = 0;  // nullptr ohne geladene Sitzung
    virtual const interact::Interaction* interaction() = 0;
    virtual const game::View& camera() const = 0;
    // Der Lauf beginnt den Abschnitt name: Stand sichern, damit ein späterer Lauf dort einsteigen kann.
    virtual void section_begins(const std::string& /*name*/) {}
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool target(const std::string& name, float& x, float& y) = 0;
    // Ein Klick dorthin träfe die Reiter oder den Sortierknopf des Inventars, nicht die Welt.
    virtual bool over_pages(float /*x*/, float /*y*/) const { return false; }
    virtual AutopilotPick pick(float x, float y) = 0;
    virtual const std::vector<scene::ActorHit>& hits() = 0;  // Rahmen des letzten gezeichneten Bildes
    virtual bool item_label(uint32_t object, float& x, float& y) = 0;
    virtual bool dialog_point(int button, float& x, float& y) = 0;  // Fenster ohne Knöpfe: das Fenster selbst
    virtual bool inventory_open() const = 0;
    // Statistikfenster: Attribute statt Fertigkeiten oben; Liste der Fertigkeiten zur Wahl.
    virtual bool showing_attributes() const { return false; }
    virtual bool learning_skill() const { return false; }
};

enum class AutopilotResult { Running = -1, Done = 0, Stuck = 2, KnownGap = 3, GapClosed = 4 };

class Autopilot {
public:
    // shot_dir: Ordner der Wegmarken-Bilder (leer: keine). report: je Zeile des Berichts.
    Autopilot(std::vector<RouteSection> sections, std::string shot_dir, std::function<void(const std::string&)> report);

    // Ein Bild: die Eingaben dieses Bildes. Nach dem Ende bleibt er still und setzt quit.
    ScriptFrame frame(AutopilotView& v);

    AutopilotResult result() const { return result_; }
    int helps() const { return helps_; }
    const std::string& step_label() const { return step_; }  // "S6"
    // Einblendung des Schaufensters, mehrere Zeilen möglich.
    std::string overlay() const;
    // Nur Abschnitte bis zu diesem Namen (SACRED_PLAY_TO), leer: alle.
    void stop_after(std::string section) { stop_after_ = std::move(section); }
    // Beginnt beim genannten Abschnitt statt beim ersten (der Stand dazu ist geladen). false: den gibt es nicht.
    bool start_at(const std::string& section) {
        for (size_t i = 0; i < sections_.size(); ++i)
            if (sections_[i].name == section) {
                section_ = i;
                return true;
            }
        return false;
    }
    // Klasse für "hero class" (Nummern wie bei -class, Vorgabe 1 Seraphim).
    void set_hero_class(int hero_class) { hero_class_ = hero_class; }

private:
    struct Micro {
        enum class Op { Look, Move, Press, Release, PressRight, ReleaseRight, Key, Type, Aim, Shot };
        Op op = Op::Look;
        float x = 0, y = 0;
        std::string text;
        std::function<bool(float&, float&)> aim;
        bool right = false;  // Aim: mit der rechten Taste klicken
    };

    // Ergebnis eines Schritts in diesem Bild.
    enum class Step { Busy, Done, Failed };
    Step run_step(AutopilotView& v, const RouteStep& s);
    Step step_await(AutopilotView& v, const RouteStep& s);
    Step step_click(AutopilotView& v, const RouteStep& s);
    Step step_answer(AutopilotView& v, int button);
    Step step_close(AutopilotView& v);
    Step step_talk(AutopilotView& v, const RouteStep& s);
    Step step_open(AutopilotView& v, const RouteStep& s);
    // Klick auf die Klickfläche eines Skripts (MouseEvent) an der Zelle, auch wenn sie nicht begehbar ist.
    Step step_area(AutopilotView& v, const RouteStep& s);
    Step step_walk(AutopilotView& v, int cx, int cy, int radius);
    Step step_gate(AutopilotView& v, const RouteStep& s);
    Step step_march(AutopilotView& v, const RouteStep& s);
    // Ziel von "march": Zelle, Radius und Stockwerk (-1: gleich), aus Zahlen oder dem Namen einer Figur.
    struct MarchGoal {
        int x = 0, y = 0, radius = 3, floor = -1;
    };
    bool march_goal(AutopilotView& v, const RouteStep& s, MarchGoal& g);
    Step step_hunt(AutopilotView& v, const RouteStep& s);
    Step step_loot(AutopilotView& v, const RouteStep& s);
    Step step_equip(AutopilotView& v);
    Step step_buy(AutopilotView& v, const RouteStep& s);
    // One click towards selling the loot in the backpack; false when there is nothing (more) to sell.
    bool step_sell(AutopilotView& v, const game::HeroCharacter& hero);
    // What to buy next while potions are missing; may close the shop to come back for fresh ones (phase 5).
    ShopSpot next_purchase(const game::HeroCharacter& hero, const rules::ShopStock& stock, int missing);
    Step open_shop(AutopilotView& v, const RouteStep& s);
    // Detour while he walks: few healing potions left, something to pay with and a merchant close by that he has not
    // visited yet. Runs "buy" in between and then goes on with the step of the route.
    void start_errand(AutopilotView& v, const RouteStep& s);
    void end_errand(AutopilotView& v, bool failed);
    uint32_t errand_trader(AutopilotView& v) const;
    Step step_expect(AutopilotView& v, const RouteStep& s);
    Step step_compare(AutopilotView& v);

    // Handgriffe, die jederzeit dazwischenkommen: Hilfetexte schließen, Heiltrank, Angreifer abwehren.
    bool interrupt(AutopilotView& v, const RouteStep& s);
    // Ein Handgriff beim Verteilen der Punkte; false, wenn nichts (mehr) zu tun ist.
    bool train(AutopilotView& v);
    // Ein Klick auf den Boden Richtung Zelle; solange der Held noch läuft, wartet er ihn ab (höchstens 2 s).
    void walk_click(AutopilotView& v, int cx, int cy);
    void attack_click(AutopilotView& v, uint32_t enemy, bool right = false);
    void use_click(AutopilotView& v, uint32_t id, bool creature);
    // Geht auf die Kreatur zu; true, wenn er nah genug zum Ansprechen steht.
    bool walk_up_to(AutopilotView& v, const game::Creature& c);
    void click_creature(AutopilotView& v, uint32_t id);
    void click_at(float x, float y);
    void right_click_at(float x, float y);
    // Kampfkunst (Plätze der Leiste, game/arts.h): wählt den Platz mit einer bereiten Kunst mit der linken Taste und
    // klickt dann mit der rechten auf den Gegner; false, wenn keine Kunst bereit ist.
    bool use_art(AutopilotView& v, uint32_t enemy);
    // Wie ein Spieler nebenbei: Beute einsammeln, die sich lohnt; Besseres anlegen und Runen lesen (Rechtsklick im
    // Rucksack). Beide nur in Ruhe, false, wenn nichts zu tun ist.
    bool scavenge(AutopilotView& v);
    bool tidy(AutopilotView& v);
    // Hurt, hardly a potion left and nobody around: stands still until his health is back.
    bool rest(const game::HeroCharacter& hero);
    void click_dialog(AutopilotView& v, int button);
    void key(const std::string& name);
    bool fail(const std::string& why);
    void dump(AutopilotView& v);
    std::map<std::string, std::string> fingerprint(AutopilotView& v) const;
    void finish(AutopilotResult r);
    void say(const std::string& line);

    std::vector<RouteSection> sections_;
    std::string shot_dir_;
    std::function<void(const std::string&)> report_;
    std::string stop_after_;
    int hero_class_ = 1;

    size_t section_ = 0, index_ = 0;
    std::deque<Micro> queue_;
    ScriptFrame out_;
    float mx_ = -1, my_ = -1;
    bool left_ = false, right_ = false;
    int cooldown_ = 0;
    uint64_t frames_ = 0;
    uint64_t section_start_ = 0, step_start_ = 0;
    int section_limit_ = 0;  // Bilder
    std::string step_ = "S0";
    std::string passed_;  // alle Schritte des laufenden Abschnitts, für den Bericht
    std::string gap_;     // Text der laufenden "gap"-Zeile
    std::string error_;
    AutopilotResult result_ = AutopilotResult::Running;
    int helps_ = 0;
    int deaths_ = 0, potions_ = 0;
    bool protect_ = false;
    bool dead_seen_ = false;

    // Zustand des laufenden Schritts (bei jedem neuen Schritt geleert).
    struct StepState {
        int phase = 0;
        int quiet = 0;  // Bilder ohne etwas zu tun
        int tries = 0;
        uint32_t serial = 0;
        uint32_t item = 0;
        uint32_t target = 0;
        int sold = 0;  // "buy": items sold before buying
        int visits = 0;  // "buy": visits that ended with a sold out shop
        int had = 0;           // "buy": healing potions before the last purchase
        bool closing = false;  // "buy": nothing more to buy, sells the other potions as well
        double last_x = 0, last_y = 0;
        int stuck = 0;
        double far_x = 0, far_y = 0;  // Platz vor acht Klicks: wer hin und her läuft, kommt nicht voran
        int far_n = 0, wander = 0;
        int jump_x = 0, jump_y = 0;  // "gate": die Zelle des letzten Bildes, ein Sprung ist der Teleport
        uint64_t walked = 0;         // Bild des letzten Klicks zum Laufen
        std::map<uint32_t, int> attempts;
        std::set<uint32_t> refused;
        // "march": der geplante Weg, wie weit er darauf ist, sein Ziel und die Stellen, an denen er hing.
        std::vector<game::CellPos> way;
        size_t along = 0;
        int goal_x = 0, goal_y = 0, goal_floor = -1;
        std::set<int> avoid;
    };
    StepState st_;
    // Verteilen der Punkte, über Schritte hinweg.
    bool training_ = false;
    int training_clicks_ = 0;
    int training_given_up_ = 0;  // Stufe, auf der es nicht voranging
    // Kampfkünste: bis zu welchem Bild eine Kunst nach einem Versuch ruht.
    std::map<int, uint64_t> art_rest_;
    int arts_used_ = 0, scavenged_ = 0;  // für den Bericht
    int sold_ = 0, bought_ = 0;          // items sold and healing potions bought, for the report
    int resting_ = 0, rested_ = 0;       // frames of this rest and of all of them
    RouteStep errand_;                   // the detour to a merchant; empty verb: none
    uint64_t errand_since_ = 0;
    std::set<uint32_t> errands_done_;
    std::deque<std::string> clicks_;     // die letzten Klicks, für den Bericht
    uint32_t foe_ = 0;        // whom he strikes on the way, its health then, and the blows since that took none
    int foe_health_ = 0;
    int foe_blows_ = 0;
    int foe_leave_ = 0;       // frames for which he walks on instead of striking
    int aim_misses_ = 0;  // Klicks auf einen Gegner, bei denen kein Punkt der Figur ihn traf (für den Bericht)
    int still_x_ = -1, still_y_ = -1;
    uint64_t still_since_ = 0;  // seit wann der Held auf derselben Zelle steht
    // Beute und Rucksack, über Schritte hinweg.
    uint32_t scav_target_ = 0;
    uint64_t scav_since_ = 0;
    std::map<uint32_t, int> scav_tries_;
    bool tidy_open_ = false;  // das Inventar hat er selbst geöffnet
    std::map<uint32_t, int> tidy_tries_;
    std::map<std::string, std::string> remembered_;
};

}  // namespace sacred::flow
