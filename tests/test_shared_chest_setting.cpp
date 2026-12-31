// Gemeinsame Truhe (Karte 3349): Einstellung shared_chest und die zwei Zeilen im internen Menü.
#include <string>
#include <vector>

#include "check.h"
#include "re/menu_standard.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

using namespace sacred;
using sacred::test::check;

// Einstellung shared_chest (Vorgabe 1) und die zwei Zeilen im Reiter Spiel des internen Menüs.
SACRED_TEST(shared_chest_setting_and_menu) {
    const UiSettings d;
    check(d.shared_chest && format_settings(d).find("shared_chest = 1\n") != std::string::npos,
          "Vorgabe an, so geschrieben");
    UiSettings off = d;
    off.shared_chest = false;
    check(!(off == d) && !parse_settings(format_settings(off)).shared_chest, "aus: schreiben, lesen, Vergleich");
    check(!parse_settings("shared_chest = 0\n", d).shared_chest &&
              parse_settings("shared_chest = 1\n", off).shared_chest &&
              !parse_settings("shared_chest = 7\n", off).shared_chest &&
              parse_settings("shared_chest = x\n", d).shared_chest,
          "0 und 1 gelten, Fremdwerte lassen den Wert");

    InternalMenu menu;
    UiSettings out;
    menu.load(d);
    check(menu.value("shared_chest") == 1 && !menu.take_settings(&out), "Zeile an, nach dem Laden nichts zu holen");
    menu.set_value("shared_chest", 0);
    check(menu.take_settings(&out) && !out.shared_chest, "aus: die Einstellung geht zurück");
    for (const MenuLanguage l : {MenuLanguage::English, MenuLanguage::German})
        check(!InternalMenu::label_of(l, "shared_chest").empty() &&
                  !InternalMenu::label_of(l, "shared_chest_open").empty() &&
                  !InternalMenu::hint_of(l, "shared_chest_open").empty(),
              "Beschriftungen und Hinweis in beiden Sprachen");
    menu.open();
    const std::vector<std::string> tabs = menu.menu().tabs();
    for (size_t t = 0; t < tabs.size(); ++t)
        if (tabs[t] == re::menu::kTabGame) menu.select_tab(int(t));
    int row = -1, i = 0;
    for (const re::menu::Entry* e : menu.menu().rows()) {
        if (std::string(e->id) == "shared_chest_open") row = i;
        ++i;
    }
    menu.select_row(row);
    menu.press(re::menu::Nav::Activate);
    const std::vector<MenuCommand> cmds = menu.take_commands();
    check(row >= 0 && cmds.size() == 1 && cmds[0].kind == MenuCommand::Kind::OpenChest,
          "die Zeile \"öffnen\" gibt den Befehl");
}
