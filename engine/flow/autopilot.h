#pragma once
// Autopilot (sacred.exe -autopilot, docs/durchspielen.md): spielt vom Programmstart an in einem Lauf, nur mit dem, was
// ein Spieler hat. Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich
// Maus und Tasten zurück (ScriptFrame ohne dessen Spielbefehle). Die eine Hilfe ist die Unverwundbarkeit der Route
// ("protect on"): jeder Treffer, den sie abfängt, wird gezählt. Der Weg steht je Abschnitt in
// tests/playthrough/NN_name.route und wird zur Laufzeit gelesen. Ablauf deterministisch: er zählt Bilder, keine Uhr.
// Die Befehle der Route stehen in flow/autopilot_route.h.
// Von sich aus, wie ein Spieler nebenbei: Punkte eines Stufenaufstiegs verteilen (in walk, gate, loot, open, touch,
// wenn kein Gegner nahe ist): "+" neben der Bildnisspalte, dann die "+" des Statistikfensters, dann schließen.
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "flow/autopilot_items.h"
#include "flow/autopilot_route.h"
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

// Alle *.route des Ordners nach Namen; wirft, wenn keine da ist. Eine andere Klasse als 1 (Seraphim, Nummern wie bei
// -class) spielt 01_start, die Routen aus dem Unterordner klasse<n> und dann die gemeinsamen ab 09_porto.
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
    // A click there would hit the bar at the bottom or the portrait (the options button opens the game menu).
    virtual bool over_bar(float /*x*/, float /*y*/) const { return false; }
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
    const std::string& step_label() const { return step_; }                         // "S6"
    bool idle_frame() const { return frames_ < rest_until_ && frames_ % 10 != 0; }  // resting
    // Einblendung des Schaufensters, mehrere Zeilen möglich; recording: section and step only.
    std::string overlay(bool recording) const;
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

    enum class Step { Busy, Done, Failed };
    Step run_step(AutopilotView& v, const RouteStep& s);
    Step step_await(AutopilotView& v, const RouteStep& s);
    Step step_click(AutopilotView& v, const RouteStep& s);
    Step step_answer(AutopilotView& v, int button);
    Step step_close(AutopilotView& v);
    Step step_talk(AutopilotView& v, const RouteStep& s);
    Step touch_object(AutopilotView& v, const game::WorldObject& o);
    Step step_open(AutopilotView& v, const RouteStep& s);
    // Klick auf die Klickfläche eines Skripts (MouseEvent) an der Zelle, auch wenn sie nicht begehbar ist.
    Step step_area(AutopilotView& v, const RouteStep& s);
    Step step_walk(AutopilotView& v, int cx, int cy, int radius);
    Step step_gate(AutopilotView& v, const RouteStep& s);
    // "gate", close by: a click that takes him onto exactly this cell or over it; false: the usual click towards it.
    bool aim_onto(AutopilotView& v, const game::CellPos& gate, float& x, float& y);
    Step step_march(AutopilotView& v, const RouteStep& s);
    // Ziel von "march": Zelle, Radius und Stockwerk (-1: gleich), aus Zahlen oder dem Namen einer Figur.
    struct MarchGoal {
        int x = 0, y = 0, radius = 3, floor = -1;
    };
    bool march_goal(AutopilotView& v, const RouteStep& s, MarchGoal& g);
    Step step_hunt(AutopilotView& v, const RouteStep& s);
    // "hunt": he gets nowhere with this foe. One without a name he leaves alone; around the named one he tries each
    // free cell once (strike_from_sides), and when no blow lands the step fails with a line about him (named_lives).
    void leave_foe(game::GameSession& s, const game::Creature& c, bool named, const std::string& why);
    Step strike_from_sides(AutopilotView& v, const game::Creature& c);
    Step named_lives(game::GameSession& s, const game::Creature& c, const char* why);
    Step step_loot(AutopilotView& v, const RouteStep& s);
    Step step_equip(AutopilotView& v);
    Step step_buy(AutopilotView& v, const RouteStep& s);
    // One click towards selling the loot in the backpack; false when there is nothing (more) to sell.
    bool step_sell(AutopilotView& v, const game::HeroCharacter& hero, const rules::ShopStock& stock);
    Step throw_away(AutopilotView& v, const game::HeroCharacter& hero);
    // What to buy next while potions are missing; may close the shop to come back for fresh ones (phase 5).
    ShopSpot next_purchase(const game::HeroCharacter& hero, const rules::ShopStock& stock, const RouteStep& s);
    // With the goods sold the backpack sorts well: the free cells lie together for big loot. Full it mostly fails.
    Step leave_shop(AutopilotView& v, const game::HeroCharacter& hero);
    bool come_again();  // shuts the shop and opens it anew; false after kShopVisits
    Step open_shop(AutopilotView& v, const RouteStep& s);
    // Detour while he walks to a new merchant close by, when he has few healing potions and can pay for more.
    void start_errand(AutopilotView& v, const RouteStep& s);
    // Out of potions with gold in his pocket: back to the nearest merchant he knows, and here again.
    void start_supply_run(AutopilotView& v);
    void end_errand(AutopilotView& v, Step result);
    uint32_t errand_trader(AutopilotView& v) const;
    Step step_expect(AutopilotView& v, const RouteStep& s);
    Step step_compare(AutopilotView& v);

    // Handgriffe, die jederzeit dazwischenkommen: Hilfetexte schließen, Heiltrank, Angreifer abwehren.
    bool drink(AutopilotView& v);  // a healing potion when the next blows could kill him
    bool interrupt(AutopilotView& v, const RouteStep& s);
    // Ein Handgriff beim Verteilen der Punkte; false, wenn nichts (mehr) zu tun ist.
    bool train(AutopilotView& v);
    // Ein Klick auf den Boden Richtung Zelle; solange der Held noch läuft, wartet er ihn ab (höchstens 2 s).
    void walk_click(AutopilotView& v, int cx, int cy);
    void attack_click(AutopilotView& v, uint32_t enemy, bool right = false);
    void use_click(AutopilotView& v, uint32_t id, bool creature = false);
    // Geht auf die Kreatur zu; true, wenn er nah genug zum Ansprechen steht.
    bool walk_up_to(AutopilotView& v, const game::Creature& c);
    void click_creature(AutopilotView& v, uint32_t id);
    void click_at(float x, float y);
    void right_click_at(float x, float y);
    // Picks a slot of the bar with an art that is ready (game/arts.h) and right-clicks the enemy; false: none ready.
    bool use_art(AutopilotView& v, uint32_t enemy);
    // Wie ein Spieler nebenbei: Beute einsammeln, die sich lohnt; Besseres anlegen und Runen lesen (Rechtsklick im
    // Rucksack). Beide nur in Ruhe, false, wenn nichts zu tun ist.
    bool scavenge(AutopilotView& v);
    bool tidy(AutopilotView& v);
    // "wait" is over; its time also runs while he fights.
    bool waited(const RouteStep& s);
    // Counts a blow at the enemy; true after too many without damage: something is between them, move elsewhere.
    bool blows_in_vain(const game::GameSession& s, uint32_t enemy);
    // Hurt, hardly a potion left and nobody around: stands still until his health is back.
    bool rest(const game::HeroCharacter& hero);
    // The step needs the running game, but a menu lies over it: closes it or gives up. true: the frame is used.
    bool leave_menu(AutopilotView& v, const RouteStep& s);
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
    uint64_t frames_ = 0, rest_until_ = 0, blow_until_ = 0, drink_after_ = 0;  // when each of these pauses ends
    uint64_t section_start_ = 0, step_start_ = 0;
    int section_limit_ = 0;  // Bilder
    std::string step_ = "S0";
    std::string passed_, gap_;  // the steps of the section, for the report; the text of the "gap" line
    std::string error_;
    AutopilotResult result_ = AutopilotResult::Running;
    int helps_ = 0, deaths_ = 0, potions_ = 0;
    bool protect_ = false;
    int wary_ = 0;  // "wary": so many cells marches keep away from enemies
    bool dead_seen_ = false;
    bool film_runs_ = false;            // a film was on in the frame before
    int films_ = 0, films_before_ = 0;  // films that began in this step and in the step before

    struct StepState {  // Zustand des laufenden Schritts, bei jedem neuen Schritt geleert
        int phase = 0;
        int quiet = 0;  // Bilder ohne etwas zu tun
        int tries = 0;
        uint32_t serial = 0, item = 0, target = 0;
        uint64_t since = 0;  // "wait": the frame it began
        int sold = 0;        // "buy": items sold before buying
        int menus = 0;       // how often the game menu was in the way
        // "buy": visits that ended with a sold out shop, clicks on the merchant, the visit he walks up blindly for
        int visits = 0, spoken = 0, blind_visit = -1;
        int had = 0;                           // "buy": healing potions before the last purchase
        bool closing = false, sorted = false;  // "buy": nothing more to buy, sells the other potions; sorted up
        double last_x = 0, last_y = 0;
        int stuck = 0;
        double far_x = 0, far_y = 0;  // Platz vor acht Klicks: wer hin und her läuft, kommt nicht voran
        int far_n = 0, wander = 0;
        bool jumped = false;         // "gate": between two looks he was suddenly far away, that is the teleport ...
        int jump_x = 0, jump_y = 0;  // ... and the cell he left
        bool onto = false;           // "gate": he has to step onto the cell itself
        int onto_tries = 0;
        uint64_t walked = 0;  // Bild des letzten Klicks zum Laufen
        std::map<uint32_t, int> attempts;
        double held_x = 0, held_y = 0;  // "hunt": where he stood at the last look at an approach
        int held = 0;                   // and the looks in a row without a step
        // "hunt": the last try at the named one, from the cells beside him
        bool from_sides = false;
        int side = 0, side_clicks = 0, side_health = 0;
        uint64_t side_since = 0;
        std::set<uint32_t> refused;
        // "march": der geplante Weg, wie weit er darauf ist, sein Ziel und die Stellen, an denen er hing.
        std::vector<game::CellPos> way;
        size_t along = 0;
        int goal_x = 0, goal_y = 0, goal_floor = -1;
        std::set<int> avoid;
        std::set<int> sectors;  // "march" while wary: those he planned in
    };
    StepState st_;
    // Verteilen der Punkte, über Schritte hinweg.
    bool training_ = false;
    bool tidy_open_ = false;  // das Inventar hat er selbst geöffnet
    int training_clicks_ = 0;
    int training_given_up_ = 0;  // Stufe, auf der es nicht voranging
    // Kampfkünste: bis zu welchem Bild eine Kunst nach einem Versuch ruht.
    std::map<int, uint64_t> art_rest_;
    struct ArtTry {
        int id = 0;
        uint32_t enemy = 0;
        int health = 0;  // of the enemy, before the art
        int vain = 0;    // arts in a row that took none of it
    };
    ArtTry art_try_;
    int arts_used_ = 0, scavenged_ = 0;  // für den Bericht
    int sold_ = 0, bought_ = 0;          // items sold and healing potions bought, for the report
    int resting_ = 0, rested_ = 0, aim_misses_ = 0, outside_ = 0;  // rest frames, foe clicks missed or left of view
    RouteStep errand_;                                             // the detour to a merchant; empty verb: none
    uint64_t errand_since_ = 0, errand_limit_ = 0;
    std::deque<RouteStep> supply_;             // what is left to do of a way back for potions
    std::map<uint32_t, game::CellPos> shops_;  // merchants he traded with, by creature
    uint32_t potion_price_ = 0;                // of the last healing potion he saw on sale
    uint64_t supply_next_ = 0;                 // not before this frame
    int supply_runs_ = 0, supply_runs_here_ = 0;
    std::set<uint32_t> errands_done_;
    std::deque<std::string> clicks_;  // die letzten Klicks, für den Bericht
    uint32_t foe_ = 0;                // whom he strikes on the way, its health then, and the blows since that took none
    int foe_health_ = 0, foe_blows_ = 0, foe_side_ = 0;
    bool sort_due_ = false;                                          // loot fits by its cells, but not in one piece
    uint64_t foe_leave_until_ = 0;                                   // until this frame he walks instead of striking
    int health_ = 0, blow_ = 0;                                      // health at the last look, the hardest blow
    int still_x_ = -1, still_y_ = -1, gate_x_ = -99, gate_y_ = -99;  // gate: the one he last went through
    uint32_t scav_target_ = 0;                                       // Beute, zu der er unterwegs ist
    uint64_t still_since_ = 0;                                       // seit wann der Held auf derselben Zelle steht
    // Beute und Rucksack, über Schritte hinweg.
    uint64_t scav_since_ = 0, sort_next_ = 0;  // on his way since; not to sort the backpack before this frame
    std::map<uint32_t, int> scav_tries_, tidy_tries_;
    std::map<std::string, std::string> remembered_;
};

}  // namespace sacred::flow
