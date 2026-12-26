#pragma once
// Internes Menü im Spiel (re-playbook HANDBUCH.md Abschnitt 37, docs/module-ui.md "Internes Menü"): Reiter mit
// Einstellungen (Oberfläche, Grafik, Ton, Steuerung, Spiel), die in dieselbe sacred.ini gehen wie vom Launcher, und
// drei Reiter nur für Entwickler (Cheats, Teleporter, Entwickler), sichtbar nur bei Freischaltung im Launcher
// (-cheat-menu). Aufbau, Navigation und Werte kommen vom Baustein re/menu.h (anvil); dieses Paket liefert die
// Eintragstabelle, die Beschriftungen (Englisch und Deutsch), das Zeichnen auf die Oberfläche (ui/ui.h) und die Maus.
//
// Das Menü tut nichts am Spiel: Einstellungen holt der Aufrufer mit take_settings ab (er wendet sie an und schreibt
// die Datei), alles andere sind Befehle (take_commands): Cheats über flow/cheats.h CheatCommand, die flow::apply_cheat
// ausführt, Sprünge zu festen Orten und Schalter des Reiters Entwickler.
//
// Eingabe wie PortalView: frame() wertet Maus und Tasten des Bildes aus und zeichnet (ohne Renderer nur die Logik).
// Solange das Menü offen ist, gehören ihm Pfeiltasten, Enter, Bild auf/ab und Tabulator, Zahlen und das Mausrad
// (is_open); Esc geht über back(), die Taste des Menüs über toggle(). Ein Klick darüber gehört nicht der Welt (over).
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "flow/cheats.h"
#include "flow/places.h"
#include "gfx/types.h"
#include "re/menu.h"
#include "ui/achievement_page.h"
#include "ui/settings.h"
#include "ui/ui.h"

namespace sacred {

enum class MenuLanguage { English, German };

// Eine Zeile der sacred.ini als Schlüssel und Wert (Abschnitte gibt es nicht, Kommentare entfallen).
using IniMap = std::map<std::string, std::string>;
IniMap ini_lines(const std::string& text);
std::string ini_text(const IniMap& m);
// Store für re::menu::Menu über einer solchen Tabelle; der Abschnitt zählt nicht. Unbekannte Schlüssel bleiben.
re::menu::Store ini_store(IniMap& m);

// What the hero has after a jump of the Teleporter tab.
enum class TeleportHero : uint8_t { Carried, NewGame, Everything };

struct MenuCommand {
    enum class Kind : uint8_t {
        Cheat,      // cheat: flow::apply_cheat
        Teleport,   // to the place (x, y) named text, with the hero of hero_mode
        Set,        // Schalter des Reiters Entwickler: id und value (dev_weather, dev_turbo, dev_daytime)
        SaveNow,    // Zeile "Jetzt speichern" im Reiter Spiel (Auto-Save, flow/autosave.h)
        OpenChest,  // Zeile "Gemeinsame Truhe öffnen" im Reiter Spiel (game/shared_chest.h)
    };
    Kind kind = Kind::Cheat;
    CheatCommand cheat;
    int x = 0, y = 0, floor = 0;
    TeleportHero hero_mode = TeleportHero::Carried;
    uint32_t hero_class = 1;  // of a new hero (Creature.pak id), if one is made
    std::string id, text;     // text: Name der gewählten Stufe (rain, 4, ...)
    int value = 0;
};

// Was das Spiel dem Menü in diesem Bild an Eingaben gibt, die UiInput nicht kennt.
struct MenuKeys {
    bool next_tab = false, prev_tab = false;  // Bild ab, Tabulator / Bild auf, Umschalt und Tabulator
    int wheel = 0;                            // Rasten des Mausrads, positiv nach oben
    int captured = 0;                         // Taste, die die Tastenfangzeile aufnimmt (0: keine)
};

class InternalMenu {
public:
    InternalMenu();
    ~InternalMenu() = default;
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;
    InternalMenu(InternalMenu&&) = delete;
    InternalMenu& operator=(InternalMenu&&) = delete;

    void set_language(MenuLanguage l) { language_ = l; }
    MenuLanguage language() const { return language_; }
    // Hintergrundmodus und Autopilot: false, dann öffnet das Menü nie (re::menu::Menu::set_allowed).
    void set_allowed(bool on) { menu_.set_allowed(on); }
    // Reiter Cheats, Teleporter und Entwickler sichtbar (Freischaltung im Launcher, nie im Original-Modus).
    void set_developer(bool on);

    bool is_open() const { return menu_.is_open(); }
    void open() { menu_.open(); }
    void close();
    void toggle() { menu_.is_open() ? close() : open(); }
    // Esc: bricht eine Eingabe oder die Tastenfangzeile ab, sonst schließt es das Menü. false, wenn es zu ist.
    bool back();
    bool capturing() const { return menu_.capturing(); }
    // Ob die Taste in die Tastenfangzeile passt, die gerade wartet (Menütaste oder Aktionstaste, ui/key_binds.h).
    bool capture_allowed(int vk) const;

    // Einstellungen: die Werte des Menüs aus s lesen. Danach liefert take_settings jede Änderung, die der Spieler am
    // Menü macht, als vollständigen Stand (aus s und den geänderten Schlüsseln).
    void load(const UiSettings& s);
    bool take_settings(UiSettings* out);
    std::vector<MenuCommand> take_commands();
    // Liste der Erfolge (ui/achievement_page.h): die Zeile "Erfolge anzeigen" im Reiter Spiel öffnet sie, solange sie
    // offen ist (achievements_open), reicht die Anwendung in jedem Bild die Zeilen herein (set_achievements). Esc
    // (back) und Enter schließen sie, das Menü bleibt offen.
    bool achievements_open() const { return page_.is_open() && !page_stats_; }
    void set_achievements(std::vector<AchievementRow> rows, std::string note);
    // Dieselbe Seite für die Sitzungsstatistik (Zeile "Sitzungsstatistik anzeigen", Karte #3345).
    bool stats_open() const { return page_.is_open() && page_stats_; }
    void set_stats(std::vector<AchievementRow> rows, std::string note);
    // Destinations of the Teleporter tab (flow/places.h), from the game data.
    void set_places(std::vector<flow::Place> places);
    const std::vector<flow::Place>& places() const { return places_; }
    // The place of the rows Where and Place, nullptr without places.
    const flow::Place* selected_place() const;

    // Zeile unter dem Menü (Antwort auf den letzten Befehl).
    void set_status(std::string text) { status_ = std::move(text); }
    const std::string& status() const { return status_; }

    // Zustand der Cheats in die Zeilen des Reiters Cheats übernehmen (frame tut das in jedem Bild).
    void sync_cheats(const Cheats& c);
    // Bedient und zeichnet das Menü. cheats: Zustand, den die Zeilen des Reiters Cheats anzeigen.
    void frame(Ui& ui, const UiInput& in, const MenuKeys& keys, const Cheats& cheats);
    // Bildschirmpunkt über dem offenen Menü (Stand des letzten Bilds).
    bool over(float mx, float my) const;

    // Tastendruck wie vom Spieler: Pfeil, Enter, Reiterwechsel. Bei Änderungen entstehen Befehle und Einstellungen.
    void press(re::menu::Nav n);
    // Wählt einen Reiter oder eine Zeile des Reiters (über die Navigation des Bausteins).
    void select_tab(int tab);
    void select_row(int row);
    // Setzt den Wert eines Eintrags, als hätte ihn der Spieler eingegeben (Zahleneingabe, Tests).
    void set_value(const char* id, int value);
    // Wie set_value, aber ohne Befehl: Anfangswert eines Schalters der Entwickler-Reiter nach den Startschaltern.
    void preset(const char* id, int value) { menu_.set(id, value); }
    int value(const char* id) const { return menu_.value(id); }
    // Zahleneingabe auf der gewählten Zeile (Ziffern bis Enter), leer ohne Eingabe.
    const std::string& typing() const { return edit_; }

    const re::menu::Menu& menu() const { return menu_; }
    // Mittelpunkt einer Zeile bzw. eines Reiters auf dem Bildschirm (Stand des letzten Bilds), für Tests und Skripte.
    bool row_center(const char* id, float* sx, float* sy) const;
    bool tab_center(int tab, float* sx, float* sy) const;

    // Die Eintragstabelle und die Beschriftungen, getrennt für die Tests: eine Zeichenkette ist leer, wenn es keine
    // Beschriftung gibt.
    static const std::vector<re::menu::Entry>& entries();
    static std::string label_of(MenuLanguage l, const std::string& id);
    // Hinweis zur gewählten Zeile (wirkt nach Neustart, wirkt im Spiel noch nicht, Bedeutung der Zahlen), leer ohne.
    static std::string hint_of(MenuLanguage l, const std::string& id);

private:
    struct Layout {
        RectF box;  // virtuell
        std::vector<RectF> tabs, rows;
        float foot = 0;
    };
    Layout layout(Ui& ui) const;
    void act(const char* id);
    int places_in_group() const;
    void clamp_place();
    void before();
    void after();
    void persist();
    bool number_row() const;
    void commit_edit();
    void keyboard(const UiInput& in, const MenuKeys& keys);
    void capture_key(int vk);
    void mouse(Ui& ui, const UiInput& in, const MenuKeys& keys, const Layout& lay);
    void click_row(Ui& ui, const Layout& lay, size_t i);
    void wheel_rows(Ui& ui, const Layout& lay, int wheel);
    void draw(Ui& ui, const Layout& lay) const;
    void draw_tabs(Ui& ui, const Layout& lay) const;
    void draw_row(Ui& ui, const RectF& r, const re::menu::Entry& e, bool sel) const;
    void draw_foot(Ui& ui, const Layout& lay) const;
    void frame_page(Ui& ui, const UiInput& in, const MenuKeys& keys);

    re::menu::Menu menu_;
    AchievementPage page_;
    bool page_stats_ = false;  // page_ zeigt die Statistik statt der Erfolge
    MenuLanguage language_ = MenuLanguage::English;
    UiSettings base_;
    IniMap kv_;  // aktueller Stand als Zeilen der Datei
    std::map<std::string, std::string>
        canon_;  // Schreibweise des Menüs je Schlüssel beim Laden: nur Änderungen schreiben
    bool dirty_ = false, developer_ = false;
    std::vector<int> snapshot_;  // Werte der beobachteten Zeilen vor einer Eingabe
    std::vector<MenuCommand> commands_;
    std::string edit_, status_;
    std::vector<flow::Place> places_;
    int group_ = 0;                           // tp_group of the last input: a change starts at its first place
    RectF window_{};                          // Bildschirm, w = 0 ohne
    std::vector<RectF> row_hits_, tab_hits_;  // Bildschirm
    std::vector<std::string> row_ids_;
};

}  // namespace sacred
