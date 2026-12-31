// Anzeige der Erfolge (Karte #3344): Toast (hud/achievement_toast.h), Liste im internen Menü (ui/achievement_page.h)
// und die Einstellung achievements. Alles ohne Renderer und ohne Spieldaten.
#include <string>
#include <vector>

#include "check.h"
#include "game/session_stats.h"
#include "gfx/viewport.h"
#include "hud/achievement_toast.h"
#include "re/menu_standard.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

using re::menu::Nav;

hud::Toast toast(const char* title) {
    hud::Toast t;
    t.heading = "Achievement unlocked";
    t.title = title;
    t.text = "text";
    return t;
}

struct Rig {
    FontCache fonts;
    Ui ui{fonts};
    UiScale scale = make_ui_scale(1280, 720);
    InternalMenu menu;
    Cheats cheats;
    MenuKeys keys;
    UiInput in;
    void frame() {
        ui.begin(nullptr, scale, in);
        menu.frame(ui, in, keys, cheats);
        keys = MenuKeys();
        in = UiInput();
    }
    // Reiter Spiel, Zeile auslösen.
    void trigger(const char* id) {
        const std::vector<std::string> tabs = menu.menu().tabs();
        for (size_t i = 0; i < tabs.size(); ++i)
            if (tabs[i] == re::menu::kTabGame) menu.select_tab(int(i));
        const std::vector<const re::menu::Entry*> rows = menu.menu().rows();
        for (size_t i = 0; i < rows.size(); ++i)
            if (std::string(rows[i]->id) == id) menu.select_row(int(i));
        menu.press(Nav::Activate);
    }
    void open_list(size_t count) {
        menu.open();
        trigger("achievements_list");
        std::vector<AchievementRow> rows(count);
        for (size_t i = 0; i < count; ++i) {
            rows[i].title = "A" + std::to_string(i);
            rows[i].text = "text";
            rows[i].target = 10;
            rows[i].value = int64_t(i);
        }
        menu.set_achievements(rows, "note");
        frame();
    }
};

}  // namespace

SACRED_TEST(achievements_toast_timing) {
    FontCache fonts;
    Ui ui{fonts};
    ui.begin(nullptr, make_ui_scale(1280, 720), UiInput());
    hud::AchievementToasts t;
    check(!t.showing() && t.alpha() == 0, "ohne Toast nichts");
    t.push(toast("one"));
    t.push(toast("two"));
    check(t.showing() && t.queued() == 2 && t.current()->title == "one", "zwei Toasts, das erste läuft");
    t.frame(ui, 0.1);
    check(t.alpha() > 0 && t.alpha() < 1, "blendet ein");
    t.frame(ui, 1.0);
    check(t.alpha() == 1.0, "steht voll");
    t.frame(ui, hud::AchievementToasts::kSeconds - 1.1 - 0.1);
    check(t.alpha() < 1.0 && t.current()->title == "one", "blendet aus");
    t.frame(ui, 0.3);
    check(t.queued() == 1 && t.current()->title == "two", "danach das zweite, nacheinander");
    t.frame(ui, 100.0);
    check(!t.showing(), "weg nach Ablauf");
}

SACRED_TEST(achievements_toast_queue_limit) {
    hud::AchievementToasts t;
    for (int i = 0; i < 20; ++i) t.push(toast(std::to_string(i).c_str()));
    check(t.queued() == hud::AchievementToasts::kMaxQueue && t.current()->title == "0",
          "höchstens acht gemerkt, das laufende bleibt");
    t.clear();
    check(!t.showing(), "clear leert");
}

SACRED_TEST(achievements_menu_page) {
    Rig r;
    r.menu.open();
    check(!r.menu.achievements_open(), "zu");
    r.trigger("achievements_list");
    check(r.menu.achievements_open(), "die Zeile öffnet die Liste");
    r.menu.set_achievements({}, "");
    r.frame();
    float x = 0, y = 0;
    check(r.menu.is_open() && !r.menu.row_center("achievements_list", &x, &y),
          "die Liste tritt an die Stelle der Reiter");
    check(r.menu.back() && !r.menu.achievements_open() && r.menu.is_open(), "Esc schließt die Liste, das Menü bleibt");
    r.frame();
    check(r.menu.row_center("achievements_list", &x, &y), "die Reiter sind wieder da");
    check(r.menu.back() && !r.menu.is_open(), "Esc noch einmal schließt das Menü");
}

SACRED_TEST(achievements_menu_page_keys) {
    Rig r;
    r.open_list(30);
    r.in.key_down = true;
    r.frame();
    r.in.key_enter = true;
    r.frame();
    check(!r.menu.achievements_open() && r.menu.is_open(), "Enter schließt die Liste");
    r.open_list(30);
    r.menu.close();
    check(!r.menu.achievements_open(), "das Menü zu schließt auch die Liste");
}

SACRED_TEST(achievements_page_scroll) {
    AchievementPage p;
    const std::vector<AchievementRow> rows(30);
    p.open();
    p.set_rows(rows, "t", "n", "c");
    p.scroll(-5);
    check(p.first() == 0, "nicht über den Anfang");
    p.scroll(5);
    check(p.first() == 5, "5 Zeilen weiter");
    p.scroll(1000);
    check(p.first() == 30 - AchievementPage::kVisible, "nicht über das Ende hinaus");
    UiInput in;
    in.key_up = true;
    check(!p.input(in, false, false, 0) && p.first() == 30 - AchievementPage::kVisible - 1, "Pfeil nach oben");
    check(!p.input(UiInput(), false, true, 0) && p.first() == 5, "Bild auf blättert eine Seite");
    p.set_rows(std::vector<AchievementRow>(3), "t", "n", "c");
    check(p.first() == 0, "weniger Zeilen als eine Seite: oben");
    UiInput esc;
    esc.key_escape = true;
    check(p.input(esc, false, false, 0) && !p.is_open(), "Esc schließt");
}

SACRED_TEST(achievements_page_click_close) {
    AchievementPage p;
    p.open();
    p.set_rows({}, "t", "n", "c");
    const RectF b = AchievementPage::close_button();
    check(!p.click(b.x - 5, b.y - 5) && p.is_open(), "Klick daneben tut nichts");
    check(p.click(b.x + 5, b.y + 5) && !p.is_open(), "Klick auf Schließen schließt");
    const RectF box = AchievementPage::box();
    check(box.y + box.h <= 768.0f && box.x >= 0 && box.x + box.w <= 1024.0f, "der Kasten passt in 1024 x 768");
}

SACRED_TEST(achievements_menu_toggle_and_labels) {
    check(InternalMenu::label_of(MenuLanguage::German, "achievements") == "Erfolge (Engine)" &&
              InternalMenu::label_of(MenuLanguage::English, "achievements_list") == "Show achievements" &&
              !InternalMenu::hint_of(MenuLanguage::German, "achievements").empty(),
          "Beschriftungen und Hinweis in beiden Sprachen");
    Rig r;
    const UiSettings s;
    check(s.achievements, "Vorgabe an");
    r.menu.load(s);
    r.menu.open();
    check(r.menu.value("achievements") == 1, "das Menü zeigt die Einstellung");
    r.menu.set_value("achievements", 0);
    UiSettings changed;
    check(r.menu.take_settings(&changed) && !changed.achievements, "Umschalten geht als Einstellung zurück");
}

SACRED_TEST(achievements_setting_file) {
    UiSettings s;
    check(format_settings(s).find("achievements = 1\n") != std::string::npos, "Vorgabe 1 steht in der Datei");
    s = parse_settings("achievements = 0\n", s);
    check(!s.achievements && format_settings(s).find("achievements = 0\n") != std::string::npos,
          "0 gelesen und wieder geschrieben");
    check(!parse_settings("achievements = 7\n", s).achievements && parse_settings("achievements = x\n", s) == s,
          "ungültige Werte lassen den Wert");
    UiSettings other = s;
    other.achievements = true;
    check(!(other == s), "zählt beim Vergleich");
}

// Sitzungsstatistik (Karte #3345): Zähler am Ereignisbus, Schaden je Sekunde, Liste im Menü.
SACRED_TEST(session_stats_counts_and_dps) {
    events::Bus bus;
    game::SessionStats s;
    s.attach(bus);
    s.frame(1.0, 500, 40);  // Summen eines geladenen Stands zählen nicht
    events::Kill k;
    k.by_hero = true;
    k.boss = true;
    bus.emit(k);
    bus.emit(events::Kill{});  // fremder Kill
    bus.emit(events::GoldChanged{10, 25});
    bus.emit(events::GoldChanged{25, 5});
    for (int i = 0; i < 60; ++i) bus.emit(events::ItemFound{uint32_t(i), 5, 1});
    s.frame(1.0, 550, 40);
    const game::SessionCounts& n = s.counts();
    check(n.kills == 1 && n.bosses == 1 && n.gold_gained == 15 && n.gold_spent == 20, "Kills und Gold");
    check(n.dealt == 50 && n.taken == 0 && s.dps() == 10.0, "50 Schaden über 5 s");
    check(n.items == 60 && s.loot().size() == game::SessionStats::kLoot && s.loot().front().type == 59,
          "Beute-Protokoll begrenzt, neueste zuerst");
    s.frame(5.0, 550, 40);
    check(s.dps() == 0.0 && n.dealt == 50, "nach dem Fenster wieder null");
    s.attach(bus);
    check(s.counts().kills == 0 && s.loot().empty(), "neue Sitzung beginnt bei null");
}

SACRED_TEST(session_stats_menu_page) {
    Rig r;
    r.menu.open();
    r.trigger("stats_list");
    check(r.menu.stats_open() && !r.menu.achievements_open(), "die Zeile öffnet die Statistik");
    AchievementRow row;
    row.title = "Kills";
    row.right = "3";
    r.menu.set_stats({row}, "note");
    r.frame();
    check(r.menu.back() && !r.menu.stats_open() && r.menu.is_open(), "Esc schließt sie");
    r.trigger("achievements_list");
    check(r.menu.achievements_open() && !r.menu.stats_open(), "danach wieder die Erfolge");
}
