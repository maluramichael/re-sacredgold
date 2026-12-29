// Paket net, Oberfläche (docs/module-net.md "Spielsuche"): Spielsuche im Frontend ohne Renderer (Liste, Beitreten,
// Sitzung erstellen, Direkt verbinden, Heldenwahl im Mehrspieler) und die Schlüssel des Mehrspielers in sacred.ini.
#include <string>
#include <vector>

#include "check.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/settings.h"

using namespace sacred;
using sacred::test::check;

namespace {

void ui_click(Frontend& fe, float sx, float sy) {
    UiInput in;
    in.mouse_x = sx;
    in.mouse_y = sy;
    in.dt = 0.02;
    fe.frame(nullptr, 1920, 1080, in);
    in.mouse_down = in.mouse_pressed = true;
    fe.frame(nullptr, 1920, 1080, in);
    in.mouse_down = in.mouse_pressed = false;
    in.mouse_released = true;
    fe.frame(nullptr, 1920, 1080, in);
}

void ui_click_virtual(Frontend& fe, const RectF& v) {
    const RectF s = fe.ui_scale(1920, 1080).place(RectF{v.x + v.w / 2, v.y + v.h / 2, 0, 0});
    ui_click(fe, s.x, s.y);
}

void ui_type(Frontend& fe, const std::string& text, int backspaces = 0) {
    UiInput in;
    in.dt = 0.02;
    for (int i = 0; i < backspaces; ++i) {
        in.key_backspace = true;
        fe.frame(nullptr, 1920, 1080, in);
    }
    in.key_backspace = false;
    in.typed = text;
    fe.frame(nullptr, 1920, 1080, in);
}

bool start_event(const std::vector<FrontendEvent>& ev, FrontendEvent* out) {
    for (const FrontendEvent& e : ev)
        if (e.kind == FrontendEvent::Kind::StartGame) {
            *out = e;
            return true;
        }
    return false;
}

}  // namespace

SACRED_TEST(net_session_browser_ui) {
    FontCache cache;
    FrontendData data;
    // Hauptmenü "Mehrspieler" öffnet die Spielsuche und fordert die Liste an.
    Frontend fe(Look::Underworld, cache, data);
    fe.take_events();
    ui_click_virtual(fe, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[2]));
    check(fe.screen() == Screen::MpMenu, "Mehrspieler öffnet das Untermenü des Originals");
    ui_click_virtual(fe, Frontend::menu_entry_rect(fe.menu_entries(Screen::MpMenu)[0]));  // Local Network
    bool refresh = false;
    for (const FrontendEvent& e : fe.take_events()) refresh = refresh || e.kind == FrontendEvent::Kind::RefreshSessions;
    check(fe.screen() == Screen::Multiplayer && refresh, "Mehrspieler öffnet die Spielsuche und fordert die Liste an");
    std::vector<SessionRow> rows(2);
    rows[0].name = "Erste";
    rows[0].address = "127.0.0.1:26180";
    rows[0].players = 1;
    rows[0].max_players = 4;
    rows[0].listing_id = 5;
    rows[1].name = "Fremde Mods";
    rows[1].address = "127.0.0.1:26182";
    rows[1].compatible = false;
    rows[1].listing_id = 6;
    fe.set_sessions(rows);
    ui_click_virtual(fe, Frontend::mp_row_rect(1));
    ui_click_virtual(fe, Frontend::mp_join_rect());
    check(fe.selected_session() == 1 && fe.screen() == Screen::Multiplayer,
          "Sitzung mit anderen Mods: Beitreten gesperrt");
    ui_click_virtual(fe, Frontend::mp_row_rect(0));
    fe.set_sessions(rows);  // neue Liste behält die Auswahl über die Kennung
    check(fe.selected_session() == 0, "Auswahl bleibt beim Auffrischen der Liste");
    ui_type(fe, "Gast");
    ui_click_virtual(fe, Frontend::mp_join_rect());
    check(fe.screen() == Screen::Hero && fe.figures().size() == 8 &&
              fe.pending_multiplayer().mode == MultiplayerChoice::Mode::Join,
          "Beitreten führt in die Heldenwahl mit acht Figuren");
    ui_click_virtual(fe, fe.figures()[1].window);
    ui_click_virtual(fe, Frontend::hero_start_rect());
    FrontendEvent st;
    const bool started = start_event(fe.take_events(), &st);
    check(started && st.multiplayer.mode == MultiplayerChoice::Mode::Join &&
              st.multiplayer.address == "127.0.0.1:26180" && st.multiplayer.listing_id == 5 &&
              st.multiplayer.player_name == "Gast" && st.name == "Gast",
          "Spiel starten meldet den Beitritt mit Adresse, Kennung und Namen");

    // Sitzung erstellen: Name tippen, 6 Spieler, Unterwelt, Silber, dann die Heldenwahl.
    Frontend fc(Look::Underworld, cache, data);
    fc.open(Screen::Multiplayer);
    ui_click_virtual(fc, Frontend::mp_create_rect());
    check(fc.net_panel() == Frontend::NetPanel::Create, "Sitzung erstellen öffnet den Kasten");
    ui_type(fc, "Abend", 6);  // "Sacred" löschen
    check(fc.create_name() == "Abend", "Name getippt (Rücktaste löscht)");
    const RectF maxbar = Frontend::mp_create_max_bar();
    ui_click_virtual(fc, maxbar);  // Liste öffnen, Zeile 4 = 6 Spieler (Grundlinie bar.y + 46 + 22 * 4)
    ui_click_virtual(fc, RectF{maxbar.x, maxbar.y + 46 + 22 * 4 - 12, maxbar.w, 4});
    const RectF camp = Frontend::mp_create_campaign_bar();
    ui_click_virtual(fc, camp);
    ui_click_virtual(fc, RectF{camp.x, camp.y + 46 + 22 * 1 - 12, camp.w, 4});
    const RectF diff = Frontend::mp_create_difficulty_bar();
    ui_click_virtual(fc, diff);
    ui_click_virtual(fc, RectF{diff.x, diff.y + 46 + 22 * 1 - 12, diff.w, 4});
    ui_click_virtual(fc, Frontend::mp_panel_ok_rect());
    check(fc.screen() == Screen::Hero && fc.pending_multiplayer().mode == MultiplayerChoice::Mode::Host &&
              fc.pending_multiplayer().max_players == 6 && fc.pending_multiplayer().session_name == "Abend",
          "Weiter führt in die Heldenwahl (Host, 6 Spieler, \"Abend\")");
    ui_click_virtual(fc, fc.figures()[0].window);
    ui_click_virtual(fc, Frontend::hero_start_rect());
    const bool hosted = start_event(fc.take_events(), &st);
    check(
        hosted && st.multiplayer.mode == MultiplayerChoice::Mode::Host && st.underworld_campaign && st.difficulty == 1,
        "Spiel starten meldet die Sitzung mit Unterwelt und Silber");

    // Direkt verbinden; Zurück aus der Heldenwahl führt in die Spielsuche, Esc schließt erst den Kasten.
    Frontend fd(Look::Underworld, cache, data);
    fd.open(Screen::Multiplayer);
    ui_click_virtual(fd, Frontend::mp_direct_rect());
    ui_type(fd, "198.51.100.5:26180 !");
    check(fd.direct_address() == "198.51.100.5:26180", "Adressfeld nimmt nur Zeichen einer Adresse");
    ui_click_virtual(fd, Frontend::mp_panel_ok_rect());
    check(fd.screen() == Screen::Hero && fd.pending_multiplayer().address == "198.51.100.5:26180", "Direkt verbinden");
    ui_click_virtual(fd, Frontend::hero_back_rect());
    check(fd.screen() == Screen::Multiplayer, "Zurück aus der Heldenwahl führt in die Spielsuche");
    ui_click_virtual(fd, Frontend::mp_create_rect());
    UiInput esc;
    esc.key_escape = true;
    fd.frame(nullptr, 1920, 1080, esc);
    check(fd.net_panel() == Frontend::NetPanel::List && fd.screen() == Screen::Multiplayer, "Esc schließt den Kasten");
    fd.frame(nullptr, 1920, 1080, esc);
    check(fd.screen() == Screen::MpMenu, "Esc in der Spielsuche: Untermenü Mehrspieler");
}

SACRED_TEST(net_settings) {
    UiSettings s;
    check(s.master_server == "games.devnetik.de:26181" && s.net_port == 26180,
          "Vorgabe: Test-Master games.devnetik.de:26181, Port 26180");
    s.master_server = "master.example.org:26181";
    s.player_name = "Gast";
    s.net_port = 27000;
    const std::string text = format_settings(s);
    const UiSettings back = parse_settings(text);
    check(back == s && text.find("master_server = master.example.org:26181") != std::string::npos,
          "master_server, player_name und net_port in sacred.ini");
    const UiSettings bad = parse_settings("master_server = evil host;rm\nnet_port = 0\n", s);
    check(bad.master_server == s.master_server && bad.net_port == 27000, "kaputte Werte übergangen");
    check(!UiSettings{}.match_report && parse_settings("match_report = 1\n").match_report &&
              !parse_settings("match_report = yes\n").match_report &&
              parse_settings(format_settings(parse_settings("match_report = 1\n"))).match_report,
          "match report: off by default, only 1 turns it on, kept in sacred.ini");
    check(parse_settings("master_server =\n", s).master_server.empty(), "leerer Wert: kein Master-Server");
}
