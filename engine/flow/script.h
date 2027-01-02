#pragma once
// Testskript für die ganze Sitzung ("sacred.exe -script ..."): Klicks, Tasten, Spielbefehle und Bildaufnahmen
// zu festen Zeiten, damit Menüablauf und Spielstart ohne echte Maus reproduzierbar sind. Bauweise aus re-gruntz
// engine/flow/script.h (eigenes Projekt, übernommen und angepasst): fällige Schritte werden in Teilschritte
// zerlegt (hinfahren, drücken, loslassen), je Bild einer, damit Menü und Spiel jede Flanke sehen.
//
// Schreibweise: Schritte mit ';' getrennt, jeder "+<ms>:<befehl> <werte>" (nach dem vorigen Schritt) oder
// "t=<ms>:<befehl>" (ab Skriptbeginn); ohne Zeit gilt 0 ms nach dem vorigen. Statt Leerzeichen trennt auch ','.
// Die Zeit ist Ablaufzeit der Sitzung (mit Skript feste Schritte von 1/60 s je Bild); "await" hält das Skript
// an, bis der Zustand erreicht ist, die folgenden "+"-Zeiten zählen ab dann.
//   await ZUSTAND      warten auf logos, menu, loading, movie, game, gamemenu (flow.h)
//   click X Y          Linksklick auf Bildpixel (X, Y)
//   click NAME         Linksklick auf ein benanntes Ziel: campaign, underworld, options, extras, exit (Hauptmenü),
//                      start, back (Heldenwahl), resume, menu, quit, yes (Esc-Menü im Spiel, yes = OK der Abfrage),
//                      multiplayer (Hauptmenü), refresh, join, create, direct, ok, cancel (Spielsuche, Paket net)
//   vclick X Y         Linksklick auf einen Punkt der virtuellen Menüfläche 1024x768
//   move X Y           Maus auf Bildpixel (X, Y) fahren, ohne Klick (für Bilder mit dem Zeiger wie im Orakel)
//   move hud:NAME      Maus auf ein Ziel der Spieloberfläche fahren (wie click hud:NAME, ohne Klick; Tooltips)
//   press X Y          Maus auf (X, Y) und die linke Taste halten, bis release
//   release            linke Taste loslassen
//   rpress X Y         Maus auf Bildpixel (X, Y) und die rechte Taste halten (Kampfkunst), bis rrelease
//   rrelease           rechte Taste loslassen
//   shift on|off       Umschalt gehalten (Held geht)
//   tab on|off         Tabulator gehalten (Übersichtskarte)
//   trace DATEI [TYP]  Lage des Helden (und der Kreaturen des Typs) je Änderung protokollieren, im Format der
//                      S8-Messung am Original (docs/module-game.md); "trace off" beendet
//   hero N             Linksklick auf Figur N der Heldenwahl (0 = links)
//   click hud:NAME     Ziel der Spieloberfläche (engine/hud/hud.h Hud::target: hud:inventory, hud:cell:X:Y, hud:slot:N)
//   keypress [ctrl+|shift+]NAME  a key for what it is bound to (ui/key_binds.h), names as in ui/key_names.h
//   key NAME           Taste drücken und loslassen: esc, enter, space, up, down, left, right, i, c, l, m, backspace,
//                      delete (Eingabefelder), pgup und pgdn (Reiter des internen Menüs), f10 (internes Menü ein- und
//                      ausschalten, ui/internal_menu.h; öffnet auch im Hintergrundmodus)
//   skip               Film überspringen (wie esc)
//   type TEXT          Text tippen (Eingabefelder; Rest der Zeile, Kommas werden zu Leerzeichen)
//   say TEXT           Chatzeile senden (Mehrspieler, Rest der Zeile)
//   attack [R]         Held greift die nächste angreifbare Kreatur bis R Einheiten (Vorgabe 1.500) an, bis sie tot
//                      ist (Paket combat, docs/module-combat.md)
//   spawn TYP CX CY [N] N feindliche Kreaturen des Typs um die Zelle setzen (nur Testskript, für Bilder)
//   weather ART [N]    Wetter fest: rain, fog, snow mit Stärke N (Vorgabe 60), none (keines), release (wieder nach den
//                      Sektoren)
//   fx V [RRGGBB]      Partikel der Skripte am Helden: Variante 1, 2 (Gold der Statue), 4 oder 10, Farbe in hex
//   walk CX CY [E]     Held läuft zur Zelle (Ebene E)
//   cell CX CY         Linksklick auf die Mitte der Zelle (CX, CY)
//   cam CX CY          Kamera auf die Zelle, Folgen aus
//   follow             Kamera folgt dem Helden
//   zoom Z             Zoom (Kommazahl mit Punkt)
//   tp CX CY [E]       Held sofort auf die Zelle setzen (Teleport, löst keine Auslöser aus)
//   save N             Spielstand in Platz N schreiben (1..99), Schnappschuss für spätere Läufe
//   load N             Spielstand aus Platz N laden; 1000+n: GAMEnn.PAK des Originals
//   shot DATEI         Bild nach dem Zeichnen speichern (BMP)
//   quit               beenden
// -script @DATEI liest das Skript aus einer Datei: ein Schritt je Zeile (oder mit ';'), '#' leitet Kommentare ein.
// Beispiel: -script "await menu; +500:click campaign; +800:hero 1; +300:click start; await game; +3000:shot a.bmp;
// quit"
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace sacred::flow {

struct ScriptStep {
    enum class Kind {
        Await,
        Click,
        Target,
        VClick,
        Hero,
        Key,
        Walk,
        Cell,
        Camera,
        Follow,
        Zoom,
        Shot,
        Quit,
        Type,
        Say,
        Attack,
        Spawn,
        Weather,
        Effect,
        Move,
        Teleport,
        Save,
        Load,
        Press,
        Release,
        RPress,
        RRelease,
        Shift,
        Trace,
        Tab
    };
    int32_t time_ms = 0;  // absolute Zeit ("t=") oder Verzug nach dem vorigen Schritt
    bool absolute = false;
    Kind kind = Kind::Click;
    double v[3] = {0, 0, -1};
    int count = 0;     // Anzahl Zahlenwerte
    std::string text;  // Await: Zustand, Target: Name, Key: Taste, Shot: Datei, Type/Say: Text
};

// Inhalt einer Skriptdatei in die Schreibweise für parse_script: Kommentare weg, Zeilenenden werden ';'.
std::string script_from_lines(const std::string& file_text);

// Wirft std::runtime_error mit deutscher Meldung (Schritt und Grund), wenn das Skript nicht lesbar ist.
std::vector<ScriptStep> parse_script(const std::string& text);

// A key as the player would press it: "F1", "P", "ctrl+B", "shift+Space" (names as in ui/key_names.h).
struct KeyPress {
    int vk = 0;  // 0 none
    bool ctrl = false, shift = false;
};
KeyPress parse_key_press(const std::string& text);  // vk 0: no such key

// Was das Skript in einem Bild vorgibt.
struct ScriptFrame {
    KeyPress press;        // keypress: goes the way of the bound keys (app/key_play.h)
    bool pointer = false;  // Mauslage vom Skript
    float mouse_x = -1, mouse_y = -1;
    bool left = false;   // linke Taste gehalten
    bool right = false;  // rechte Taste gehalten (Kampfkunst, Anlegen und Runen im Rucksack)
    bool shift = false;  // Umschalt gehalten
    bool tab = false;    // Tabulator gehalten
    bool key_m = false;  // Weltkarte
    bool esc = false, enter = false, space = false, up = false, down = false, left_key = false, right_key = false;
    bool key_i = false, key_c = false;        // Inventar, Charakterfenster (engine/hud)
    bool key_l = false;                       // Questbuch
    bool key_h = false;                       // horse: down, up or call
    bool key_f10 = false;                     // internes Menü ein- und ausschalten (ui/internal_menu.h)
    bool page_up = false, page_down = false;  // voriger und nächster Reiter des internen Menüs
    bool backspace = false, del = false;      // Eingabefelder
    std::string typed;                        // getippter Text (type)
    std::vector<ScriptStep> game;             // walk, cam, follow, zoom, say, attack, spawn, tp, save, load
    std::vector<std::string> shots;           // nach dem Zeichnen speichern
    bool quit = false;
    std::vector<std::string> messages;
    bool look = false;  // dieses Bild zeichnen: der Autopilot liest danach die Rahmen der Modelle
};

class ScriptPlayer {
public:
    // Bildpixel eines Ziels (Target, VClick, Hero, Cell) zur Zeit des Teilschritts; false, wenn es fehlt.
    using Locator = std::function<bool(const ScriptStep& step, float& x, float& y)>;

    explicit ScriptPlayer(std::vector<ScriptStep> steps) : steps_(std::move(steps)) {}

    // now_ms: Ablaufzeit; state: Name des Zustands (flow.h state_name).
    ScriptFrame frame(int32_t now_ms, const std::string& state, const Locator& locate);
    bool done() const { return next_ >= steps_.size() && queue_.empty(); }
    size_t size() const { return steps_.size(); }
    // Schritt, auf den gewartet wird (für das Log), leer wenn keiner.
    std::string waiting_for() const { return waiting_; }

private:
    struct Micro {
        enum class Op { State, Locate, Game, Shot, Quit };
        Op op = Op::State;
        bool has_pointer = false;
        float x = -1, y = -1;
        bool left = false;
        bool right = false;
        int shift = -1;  // -1 unverändert, 0 los, 1 gehalten
        int tab = -1;    // wie shift
        std::string key;
        std::string typed;
        ScriptStep step;
    };
    void expand(const ScriptStep& s);
    void click_states(float x, float y, std::deque<Micro>& out) const;

    std::vector<ScriptStep> steps_;
    size_t next_ = 0;
    int32_t last_fire_ = 0;    // Zeit, zu der der vorige Schritt fällig wurde
    int32_t start_shift_ = 0;  // Verschiebung der absoluten Zeiten durch await
    std::deque<Micro> queue_;
    float mx_ = -1, my_ = -1;
    bool left_ = false;
    bool right_ = false;
    bool shift_ = false;
    bool tab_ = false;
    std::string waiting_;
};

}  // namespace sacred::flow
