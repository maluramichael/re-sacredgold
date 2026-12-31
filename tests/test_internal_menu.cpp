// Internes Menü im Spiel (HANDBUCH.md Abschnitt 37, engine/ui/internal_menu, docs/module-ui.md "Internes Menü"): die
// Eintragstabelle und ihre Beschriftungen, Laden und Speichern über die Einstellungen, Sichtbarkeit der Entwickler-
// Reiter, die Befehle der Cheat- und Teleporter-Reiter, Maus und Tastenfang ohne Fenster.
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "flow/cheats.h"
#include "gfx/viewport.h"
#include "re/menu_standard.h"
#include "ui/internal_menu.h"
#include "ui/key_names.h"
#include "ui/settings.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

using re::menu::Kind;
using re::menu::kTabCheats;
using re::menu::kTabControls;
using re::menu::kTabGame;
using re::menu::kTabPicture;
using re::menu::kTabSaves;
using re::menu::kTabSound;
using re::menu::Nav;

enum class Press { No, Yes };

// Ein Bild des Menüs ohne Renderer: Maus an (x, y), optional gedrückt.
struct MenuRig {
    FontCache fonts;
    Ui ui{fonts};
    InternalMenu menu;
    Cheats cheats;
    UiScale scale = make_ui_scale(1280, 720);
    MenuKeys keys;  // Eingaben für das nächste Bild, danach leer
    UiInput in;
    void frame(float x, float y, Press press) {
        in.mouse_x = x;
        in.mouse_y = y;
        in.mouse_pressed = press == Press::Yes;
        ui.begin(nullptr, scale, in);
        menu.frame(ui, in, keys, cheats);
        keys = MenuKeys();
        in = UiInput();
    }
    bool click_row(const char* id) {
        frame(-1, -1, Press::No);
        float x = 0, y = 0;
        if (!menu.row_center(id, &x, &y)) return false;
        frame(x, y, Press::Yes);
        return true;
    }
    bool click_tab(int tab) {
        frame(-1, -1, Press::No);
        float x = 0, y = 0;
        if (!menu.tab_center(tab, &x, &y)) return false;
        frame(x, y, Press::Yes);
        return true;
    }
    int tab_of(const std::string& name) const {
        const std::vector<std::string> t = menu.menu().tabs();
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i] == name) return int(i);
        return -1;
    }
    // Reiter und Zeile wählen und die Zeile auslösen.
    void trigger(const char* tab, const char* id) {
        menu.select_tab(tab_of(tab));
        const std::vector<const re::menu::Entry*> rows = menu.menu().rows();
        for (size_t i = 0; i < rows.size(); ++i)
            if (std::string(rows[i]->id) == id) menu.select_row(int(i));
        menu.press(Nav::Activate);
    }
};

}  // namespace

SACRED_TEST(internal_menu_table) {
    std::set<std::string> ids;
    std::vector<std::string> doubled, unlabeled, keyless;
    const auto& entries = InternalMenu::entries();
    check(re::menu::standard_problems(entries.data(), entries.size()).empty(), "anvil standard tabs and keys");
    for (const re::menu::Entry& e : entries) {
        if (!ids.insert(e.id).second) doubled.push_back(e.id);
        // Beschriftung der Zeile, ihres Reiters und aller Namen einer Auswahlliste, in beiden Sprachen.
        std::vector<std::string> need = {e.id, e.tab};
        if (e.kind == Kind::Choice && e.names)
            for (int i = 0; i <= e.max; ++i) need.push_back(e.names[i]);
        for (const std::string& id : need)
            for (const MenuLanguage l : {MenuLanguage::English, MenuLanguage::German})
                if (InternalMenu::label_of(l, id).empty()) unlabeled.push_back(id);
        // Gespeichert wird nur mit Abschnitt und Schlüssel, und der Schlüssel der Datei ist die Kennung.
        if (e.section && (!e.key || std::string(e.key) != e.id)) keyless.push_back(e.id);
        if (e.developer && e.section) keyless.push_back(std::string(e.id) + " (Entwickler, gespeichert)");
    }
    check(doubled.empty(), "keine doppelte Kennung");
    check(unlabeled.empty(), "jede Zeile, jeder Reiter und jeder Name hat Beschriftungen in Englisch und Deutsch");
    check(keyless.empty(), "Schlüssel der Datei sind die Kennungen, Entwickler-Zeilen werden nicht gespeichert");
    check(InternalMenu::label_of(MenuLanguage::English, "on") == "on" &&
              InternalMenu::label_of(MenuLanguage::German, "on") == "an" &&
              InternalMenu::label_of(MenuLanguage::German, "ui_scale") == "Oberflächengröße",
          "Beschriftungen mit echten Umlauten");
    check(InternalMenu::hint_of(MenuLanguage::English, "vsync").find("restart") != std::string::npos &&
              InternalMenu::hint_of(MenuLanguage::German, "fsaa").find("noch nicht") != std::string::npos &&
              InternalMenu::hint_of(MenuLanguage::English, "ui_scale").empty(),
          "Hinweis: wirkt nach Neustart, wirkt noch nicht, sonst keiner");
}

// Alle Einstellungen der Tabelle stehen in format_settings, und jede Grenze ist die der Datei.
SACRED_TEST(internal_menu_table_ini) {
    const std::string written = format_settings(UiSettings());
    std::vector<std::string> missing, bounds;
    for (const re::menu::Entry& e : InternalMenu::entries()) {
        if (!e.section) continue;
        if (written.find(std::string(e.key) + " = ") == std::string::npos) missing.push_back(e.key);
        if (e.kind != Kind::Number) continue;
        UiSettings s;
        const auto takes = [&](int v) {
            const UiSettings t = parse_settings(std::string(e.key) + " = " + std::to_string(v) + "\n", s);
            return format_settings(t).find(std::string(e.key) + " = " + std::to_string(v) + "\n") != std::string::npos;
        };
        if (!takes(e.min) || !takes(e.max) || takes(e.min - 1) || takes(e.max + 1)) bounds.push_back(e.key);
    }
    check(missing.empty(), "jeder gespeicherte Eintrag steht in format_settings");
    check(bounds.empty(), "Zahlengrenzen wie beim Lesen der Datei (parse_settings)");
}

SACRED_TEST(internal_menu_keys) {
    check(key_name(0x79) == "F10" && key_name(0x2D) == "Insert" && key_name('A') == "A" && key_name(200) == "200",
          "Tastennamen, unbekannte als Zahl");
    check(key_code("F10") == 0x79 && key_code("f11") == 0x7A && key_code("insert") == 0x2D && key_code("121") == 0x79 &&
              key_code("x") == 'X' && key_code("") == -1 && key_code("F13") == -1 && key_code("0") == '0' &&
              key_code("300") == -1 && key_code("unsinn") == -1,
          "Namen (Groß und klein), Zahlen und Unsinn");
    check(menu_key_allowed(0x79) && menu_key_allowed(0x7B) && menu_key_allowed(0x2D) && !menu_key_allowed(0x1B) &&
              !menu_key_allowed(0x0D) && !menu_key_allowed(0x77) && !menu_key_allowed(0x78) && !menu_key_allowed('I') &&
              !menu_key_allowed(-1),
          "erlaubt: F1 bis F7, F10 bis F12, Einfg und andere; nicht Esc, Enter, F8, F9, Spieltasten");

    const UiSettings d;
    check(d.menu_key == 0x79 && format_settings(d).find("menu_key = F10\n") != std::string::npos,
          "Vorgabe F10, so geschrieben");
    const UiSettings s = parse_settings("menu_key = F11\n", d);
    check(s.menu_key == 0x7A && parse_settings(format_settings(s), d).menu_key == 0x7A, "menu_key lesen und schreiben");
    check(parse_settings("menu_key = 123\n", d).menu_key == 0x7B, "auch als Zahl");
    check(parse_settings("menu_key = Esc\n", s).menu_key == 0x7A &&
              parse_settings("menu_key = unsinn\n", s).menu_key == 0x7A &&
              parse_settings("menu_key = F9\n", s).menu_key == 0x7A,
          "ungültige Tasten lassen den Wert");
    UiSettings t = s;
    t.menu_key = 0x2D;
    check(!(s == t), "operator== kennt menu_key");
}

SACRED_TEST(internal_menu_store) {
    // Der Store über einer Tabelle: unbekannte Schlüssel bleiben, ungültige Werte gelten als Vorgabe.
    IniMap m = {{"unbekannt", "7"},  {"sfx_volume", "999"}, {"music_volume", "40"}, {"vsync", "0"},
                {"menu_key", "F11"}, {"ui_scale", "1.25"},  {"autosave", "zwei"}};
    re::menu::Hooks hooks;
    hooks.key_name = [](int vk) { return key_name(vk); };
    hooks.key_code = [](std::string_view name) { return key_code(std::string(name)); };
    re::menu::Menu raw(InternalMenu::entries(), hooks);
    raw.load(ini_store(m));
    check(raw.value("music_volume") == 40 && raw.value("vsync") == 0 && raw.value("menu_key") == 0x7A,
          "Werte aus der Tabelle");
    check(raw.value("sfx_volume") == 64 && raw.value("autosave") == 1 && raw.value("ui_scale") == 0,
          "ungültige Werte (zu groß, Wort, unbekannte Stufe) werden zur Vorgabe");
    raw.set("vsync", 1);
    raw.save(ini_store(m));
    check(m["unbekannt"] == "7" && m["vsync"] == "1" && m["music_volume"] == "40" && m["sfx_volume"] == "999",
          "Speichern schreibt nur Geändertes, unbekannte Schlüssel und ungültige Werte bleiben");
    check(parse_settings(ini_text(m), UiSettings{}).menu_key == 0x7A, "ini_text liest sich wieder ein");

    // Das Menü über UiSettings: nur geänderte Schlüssel gehen zurück; ein ui_scale, den die Liste nicht kennt, bleibt.
    InternalMenu menu;
    UiSettings s;
    s.ui_scale = 1.25f;
    s.music_volume = 30;
    s.opt.sfx_volume = 100;
    menu.load(s);
    UiSettings out;
    check(!menu.take_settings(&out), "nach dem Laden nichts zu holen");
    menu.set_value("autosave", 0);
    check(menu.take_settings(&out) && out.opt.autosave == 0 && out.ui_scale == 1.25f && out.music_volume == 30 &&
              out.opt.sfx_volume == 100,
          "Änderung: autosave aus, der Rest bleibt, auch ui_scale 1,25");
    check(!menu.take_settings(&out), "einmal abgeholt");
    menu.open();
    menu.select_tab(1);
    menu.select_row(2);
    menu.press(Nav::Right);  // ui_scale: auto -> 1 (das Menü kannte 1,25 nicht und zeigte auto)
    check(menu.take_settings(&out) && out.ui_scale == 1.0f, "ui_scale per Pfeil: 1");
    menu.press(Nav::Left);
    check(menu.take_settings(&out) && out.ui_scale == 0.0f, "zurück auf auto");
    menu.set_value(re::settings::kWindowKey, 1);
    check(menu.take_settings(&out) && out.mode == WindowMode::Borderless, "shared window choice sets the mode");
    menu.set_value(re::settings::kSkipIntroKey, 0);
    check(menu.take_settings(&out) && !out.skip_intro, "shared skip-intro switch sets the preference");
    menu.set_value("menu_key", 0x7B);
    check(menu.take_settings(&out) && out.menu_key == 0x7B, "Taste des Menüs");
    menu.set_value("music_volume", 100);
    menu.set_value("music_volume", 500);
    check(menu.take_settings(&out) && out.music_volume == 100, "Zahlen bleiben in ihren Grenzen");
}

SACRED_TEST(internal_menu_visibility) {
    InternalMenu m;
    m.open();
    const std::vector<std::string> player_tabs = {kTabGame, kTabPicture, kTabSound, kTabControls, kTabSaves};
    check(m.is_open() && m.menu().tabs() == player_tabs, "only player tabs when cheats are locked");
    m.set_developer(true);
    auto unlocked = player_tabs;
    unlocked.insert(unlocked.end(), {kTabCheats, "developer"});
    check(m.menu().tabs() == unlocked, "the Cheats and Developer tabs follow Saves");
    m.set_developer(false);
    check(m.menu().tabs() == player_tabs, "locking cheats hides both tabs again");

    // Hintergrundmodus und Autopilot: es öffnet nie.
    InternalMenu quiet;
    quiet.set_allowed(false);
    quiet.open();
    quiet.toggle();
    check(!quiet.is_open(), "set_allowed(false): öffnet nie");
    quiet.set_allowed(true);
    quiet.toggle();
    check(quiet.is_open(), "erlaubt: öffnet");
    quiet.back();
    check(!quiet.is_open() && !quiet.back(), "Esc schließt, ein zweites Esc tut nichts");
    quiet.open();
    quiet.set_allowed(false);
    check(!quiet.is_open(), "set_allowed(false) schließt auch ein offenes Menü");
}

namespace {

// Ein Menü mit freigeschalteten Entwickler-Reitern, offen, nach einem Bild.
void open_developer(MenuRig& rig) {
    rig.menu.set_developer(true);
    rig.menu.open();
    rig.frame(-1, -1, Press::No);
}

// Wählt die Zeile mit dieser Kennung im Reiter Cheats.
void select_cheat_row(MenuRig& rig, const char* id) {
    rig.menu.select_tab(rig.tab_of(kTabCheats));
    const std::vector<const re::menu::Entry*> rows = rig.menu.menu().rows();
    for (size_t i = 0; i < rows.size(); ++i)
        if (std::string(rows[i]->id) == id) rig.menu.select_row(int(i));
}

}  // namespace

SACRED_TEST(internal_menu_cheat_switches) {
    MenuRig rig;
    rig.cheats.speed = 3.0;
    rig.cheats.god = true;
    open_developer(rig);
    check(rig.menu.value("god") == 1 && rig.menu.value("kill") == 0 && rig.menu.value("speed") == 3,
          "Zeilen zeigen den Zustand der Cheats (Startschalter)");

    rig.trigger(kTabCheats, "god");
    std::vector<MenuCommand> c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].kind == MenuCommand::Kind::Cheat && c[0].cheat.kind == CheatKind::God,
          "God: Befehl, kein eigener Zustand");
    check(rig.menu.value("god") == 1, "der Wert wartet auf die Wirkung (Zustand bleibt)");
    rig.cheats.god = false;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.value("god") == 0, "und folgt dem Zustand");

    rig.trigger(kTabCheats, "kill");
    rig.trigger(kTabCheats, "unseen");
    c = rig.menu.take_commands();
    check(c.size() == 2 && c[0].cheat.kind == CheatKind::Kill && c[1].cheat.kind == CheatKind::Unseen,
          "Kill und Unseen");

    select_cheat_row(rig, "speed");
    rig.menu.press(Nav::Right);
    c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].cheat.kind == CheatKind::Speed && c[0].cheat.value == 4, "Tempo: Pfeil rechts gibt 4");
    rig.frame(-1, -1, Press::No);
    check(rig.menu.value("speed") == 3, "ohne Wirkung bleibt der Wert beim Zustand");
}

SACRED_TEST(internal_menu_cheat_actions) {
    MenuRig rig;
    open_developer(rig);
    struct Case {
        const char* id;
        CheatKind kind;
        int64_t value;
    };
    const Case actions[] = {{"heal", CheatKind::Heal, 0},         {"killall", CheatKind::KillInSight, 0},
                            {"level", CheatKind::Level, 0},       {"attr", CheatKind::AttributePoints, 5},
                            {"skill", CheatKind::SkillPoints, 5}, {"gold1", CheatKind::Gold, 1000},
                            {"gold2", CheatKind::Gold, 10000},    {"arts", CheatKind::Arts, 0}};
    int wrong = 0;
    for (const Case& a : actions) {
        rig.trigger(kTabCheats, a.id);
        const std::vector<MenuCommand> c = rig.menu.take_commands();
        if (c.size() != 1 || c[0].kind != MenuCommand::Kind::Cheat || c[0].cheat.kind != a.kind ||
            c[0].cheat.value != a.value)
            ++wrong;
    }
    check(wrong == 0, "Heilen, alle töten, Stufe, Punkte, Gold, Künste: je ein Befehl mit dem richtigen Wert");
}

// Gegenstand: Ziffern tippen, Enter nimmt die Zahl; dann gibt die Zeile Gegenstand geben den Befehl.
SACRED_TEST(internal_menu_item_typing) {
    MenuRig rig;
    open_developer(rig);
    select_cheat_row(rig, "item_type");
    UiInput typed;
    typed.typed = "4776";
    rig.in = typed;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.typing() == "4776" && rig.menu.value("item_type") == 3015,
          "Ziffern werden getippt, noch nicht gesetzt");
    UiInput back;
    back.key_backspace = true;
    rig.in = back;
    rig.frame(-1, -1, Press::No);
    UiInput more;
    more.typed = "x6";  // Buchstaben zählen nicht
    rig.in = more;
    rig.frame(-1, -1, Press::No);
    UiInput enter;
    enter.key_enter = true;
    rig.in = enter;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.typing().empty() && rig.menu.value("item_type") == 4776, "Rücktaste, Buchstaben, Enter: 4776");
    rig.menu.take_commands();
    rig.trigger(kTabCheats, "item_give");
    const std::vector<MenuCommand> c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].cheat.kind == CheatKind::Item && c[0].cheat.value == 4776, "Gegenstand 4776 geben");
    // Esc bricht die Eingabe ab.
    select_cheat_row(rig, "item_type");
    typed.typed = "12";
    rig.in = typed;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.back() && rig.menu.typing().empty() && rig.menu.is_open() && rig.menu.value("item_type") == 4776,
          "Esc bricht die Zahleneingabe ab, das Menü bleibt");
}

SACRED_TEST(internal_menu_teleport_developer) {
    MenuRig rig;
    open_developer(rig);
    // Teleporter: the rows choose among the places handed in, Jump sends one command.
    rig.menu.set_places({{flow::PlaceGroup::Waystone, "Waystone 1", 3357, 2459},
                         {flow::PlaceGroup::Interior, "Alpha", 100, 200},
                         {flow::PlaceGroup::Interior, "Beta", 300, 400}});
    rig.trigger(kTabCheats, "tp_go");
    std::vector<MenuCommand> c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].kind == MenuCommand::Kind::Teleport && c[0].x == 3357 && c[0].y == 2459 &&
              c[0].hero_mode == TeleportHero::Carried && c[0].hero_class == 1,
          "Jump: the first waystone, the hero as carried");
    rig.menu.set_value("tp_group", 2);
    rig.menu.set_value("tp_place", 7);
    check(rig.menu.value("tp_place") == 2, "the number stops at the last place of the group");
    rig.menu.set_value("tp_hero", 2);
    rig.menu.set_value("tp_class", 6);
    rig.trigger(kTabCheats, "tp_go");
    c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].text == "Beta" && c[0].hero_mode == TeleportHero::Everything && c[0].hero_class == 8,
          "Jump: second dungeon, everything, a dwarf");
    rig.menu.set_value("tp_group", 0);
    check(rig.menu.value("tp_place") == 1, "a new group starts at its first place");

    // Entwickler: Schalter als Set-Befehle mit dem Namen der Stufe.
    rig.menu.select_tab(rig.tab_of("developer"));
    rig.menu.select_row(0);
    rig.menu.press(Nav::Right);
    c = rig.menu.take_commands();
    check(c.size() == 1 && c[0].kind == MenuCommand::Kind::Set && c[0].id == "dev_weather" && c[0].text == "rain" &&
              c[0].value == 1,
          "Wetter: Regen");
    UiSettings none;
    check(!rig.menu.take_settings(&none), "Cheats, Teleporter und Entwickler-Schalter ändern keine Einstellung");
}

SACRED_TEST(internal_menu_save_actions) {
    MenuRig rig;
    rig.menu.open();
    rig.trigger(kTabSaves, "quicksave");
    rig.trigger(kTabSaves, "quickload");
    rig.trigger(kTabSaves, "autosave_now");
    const auto commands = rig.menu.take_commands();
    check(commands.size() == 3 && commands[0].kind == MenuCommand::Kind::QuickSave &&
              commands[1].kind == MenuCommand::Kind::QuickLoad && commands[2].kind == MenuCommand::Kind::SaveNow,
          "Saves sends distinct quick-save, quick-load and auto-save commands");
}

SACRED_TEST(internal_menu_mouse) {
    MenuRig rig;
    open_developer(rig);
    float x = 0, y = 0;
    check(rig.menu.tab_center(0, &x, &y) && rig.menu.over(x, y) && !rig.menu.over(2, 2),
          "Fenster da, Klick darüber gehört ihm");
    // Alle Reiter liegen im Fenster.
    int outside = 0;
    for (int i = 0; i < int(rig.menu.menu().tabs().size()); ++i)
        if (!(rig.menu.tab_center(i, &x, &y) && rig.menu.over(x, y))) ++outside;
    check(outside == 0, "alle Reiter im Fenster (die Schrift passt)");

    check(rig.click_tab(rig.tab_of(kTabSound)) && rig.menu.menu().tab() == rig.tab_of(kTabSound),
          "Klick auf einen Reiter wechselt ihn");
    UiSettings out;
    check(rig.click_row("sound") && rig.menu.value("sound") == 0 && rig.menu.take_settings(&out) && out.opt.sound == 0,
          "Klick auf eine Ein/Aus-Zeile schaltet sie und liefert die Einstellung");
    // Zahl: Klick links bzw. rechts vom Wert ändert ihn, ein Klick auf die Beschriftung wählt nur.
    rig.menu.take_settings(&out);
    check(rig.click_row("music_volume") && rig.menu.menu().row() == 0 && rig.menu.value("music_volume") == 51,
          "Klick auf die Beschriftung einer Zahl wählt nur");
    rig.frame(-1, -1, Press::No);
    float rx = 0, ry = 0;
    check(rig.menu.row_center("music_volume", &rx, &ry), "Zeile liegt da");
    float vx = 0, vy = 0;
    rig.scale.to_virtual(rx, ry, vx, vy);
    // 15 Pixel vom rechten Ende der Zeile (309 Pixel von der Mitte): dort liegt der Pfeil rechts vom Wert.
    const RectF right = rig.scale.place(RectF{vx + 309 - 15, vy, 0, 0});
    rig.frame(right.x, right.y, Press::Yes);
    check(rig.menu.value("music_volume") == 56, "Klick auf den rechten Pfeil: +5");
    // Mausrad über der Zeile.
    rig.frame(-1, -1, Press::No);
    MenuKeys wheel;
    wheel.wheel = -2;
    rig.keys = wheel;
    rig.frame(rx, ry, Press::No);
    check(rig.menu.value("music_volume") == 46, "Mausrad nach unten: zweimal -5");
    // Zu: kein Fenster, nichts darüber.
    rig.menu.close();
    rig.frame(-1, -1, Press::No);
    check(!rig.menu.over(x, y) && !rig.menu.row_center("sound", &rx, &ry), "zu: kein Fenster, keine Zeilen");
}

SACRED_TEST(internal_menu_key_capture_and_tabs) {
    MenuRig rig;
    open_developer(rig);
    UiSettings out;
    // Klick auf die Taste: Tastenfang.
    rig.click_tab(rig.tab_of(kTabControls));
    check(rig.click_row("menu_key") && rig.menu.capturing(), "Klick auf die Taste fängt die nächste");
    MenuKeys cap;
    cap.captured = 0x7A;
    rig.keys = cap;
    rig.frame(-1, -1, Press::No);
    check(!rig.menu.capturing() && rig.menu.value("menu_key") == 0x7A && rig.menu.take_settings(&out) &&
              out.menu_key == 0x7A,
          "Taste F11 gefangen und gespeichert");
    rig.click_row("menu_key");
    check(rig.menu.capturing() && rig.menu.back() && !rig.menu.capturing() && rig.menu.is_open(),
          "Esc bricht den Tastenfang ab und lässt das Menü offen");
    // Tab und Bild auf/ab.
    MenuKeys next;
    next.next_tab = true;
    const int before = rig.menu.menu().tab();
    rig.keys = next;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.menu().tab() == before + 1, "Tabulator: nächster Reiter");
    MenuKeys prev;
    prev.prev_tab = true;
    rig.keys = prev;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.menu().tab() == before, "Umschalt und Tabulator: voriger Reiter");
    UiInput down;
    down.key_down = true;
    rig.in = down;
    rig.frame(-1, -1, Press::No);
    check(rig.menu.menu().row() == 1 || rig.menu.menu().rows().size() == 1, "Pfeil ab wählt die nächste Zeile");
    const auto rows = rig.menu.menu().rows();
    rig.menu.select_row(int(rows.size()) - 1);
    check(rig.click_row(rows.back()->id) && rig.menu.capturing(),
          "scrolling Controls keeps the last secondary binding visible and clickable");
}

// Tastenbelegung (Karte #3347): zwei Tasten je Aktion in der Datei, im Menü fangen, vergebene Taste wandert.
SACRED_TEST(key_binds_settings_and_menu) {
    UiSettings s =
        parse_settings("key_inventory = B\nkey2_inventory = F5\nkey_map = Esc\nquick_cast = 1\n", UiSettings{});
    const size_t inv = size_t(KeyAction::Inventory);
    check(s.keys.vk[inv][0] == 'B' && s.keys.vk[inv][1] == 0x74 && s.quick_cast, "zwei Tasten und quick_cast gelesen");
    check(s.keys.vk[size_t(KeyAction::Map)][0] == 'M', "gesperrte Taste lässt die Vorgabe");
    const std::string text = format_settings(s);
    check(parse_settings(text, UiSettings{}) == s && text.find("key2_map = none\n") != std::string::npos,
          "Datei und zurück, freie Taste als none");
    int asked = 0;
    const auto down = [&asked](int vk) {
        ++asked;
        return vk == 'B';
    };
    check(key_active(s.keys, KeyAction::Inventory, 0x79, down) && asked == 2, "beide Tasten werden gefragt");
    check(!key_active(s.keys, KeyAction::Inventory, 'B', down), "die Menütaste gehört dem Menü");

    InternalMenu m;
    m.load(UiSettings{});
    m.open();
    const std::vector<std::string> tabs = m.menu().tabs();
    for (size_t i = 0; i < tabs.size(); ++i)
        if (tabs[i] == kTabControls) m.select_tab(int(i));
    for (size_t i = 0; i < m.menu().rows().size(); ++i)
        if (std::string(m.menu().rows()[i]->id) == "key_inventory") m.select_row(int(i));
    m.press(re::menu::Nav::Activate);
    check(m.capturing() && m.capture_allowed('C') && !m.capture_allowed(0x1B), "Zeile wartet auf eine Aktionstaste");
    FontCache fonts;
    Ui ui{fonts};
    ui.begin(nullptr, make_ui_scale(1280, 720), UiInput());
    MenuKeys keys;
    keys.captured = 'C';
    m.frame(ui, UiInput(), keys, Cheats());
    UiSettings changed;
    check(m.take_settings(&changed) && changed.keys.vk[inv][0] == 'C' &&
              changed.keys.vk[size_t(KeyAction::Character)][0] == 0,
          "C gehört jetzt dem Inventar, der Charakter ist frei");
}
