// Spielsuche des Mehrspielers (Meilenstein 17, Paket net, docs/module-net.md "Spielsuche"): Liste der Sitzungen
// vom Master-Server, Aktualisieren, Beitreten, Sitzung erstellen, Direkt verbinden, danach die Heldenwahl. Teil von
// Frontend (frontend.h); hier liegen nur die Bildschirme, das Netz macht die Anwendung (app/game_shell.cpp) und
// füllt die Liste über set_sessions.
//
// Eigene Gestaltung im Stil des Optionsfensters (Hintergrund, Rahmen, Titelleiste, Knöpfe und Klapplisten des
// Originals, ui.h/widgets.h). Das Original hat an dieser Stelle die Fenster seiner Lobby (cUI_NetLobby und
// Verwandte, OpenSacred menus.md), die hier nicht nachgebaut werden. Wörter sind eigene (global.res hat keine
// für diese Bildschirme).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "gfx/renderer.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

enum NetWidgetId : int {
    kIdMpRefresh = 600,
    kIdMpDirect,
    kIdMpCreate,
    kIdMpBack,
    kIdMpJoin,
    kIdMpPanelCancel,
    kIdMpPanelOk,
    kIdMpMax,
    kIdMpCampaign,
    kIdMpDifficulty,
};

// Getippte Zeichen anhängen, Rücktaste nimmt ein ganzes UTF-8-Zeichen; allowed: nur diese ASCII-Zeichen (leer:
// alle druckbaren).
void edit_text(const UiInput& in, std::string* s, size_t max_bytes, const char* allowed = nullptr) {
    if (in.key_backspace && !s->empty()) {
        size_t cut = s->size() - 1;
        while (cut > 0 && (static_cast<unsigned char>((*s)[cut]) & 0xC0) == 0x80) --cut;
        s->resize(cut);
    }
    size_t i = 0;
    while (i < in.typed.size()) {
        const unsigned char c = static_cast<unsigned char>(in.typed[i]);
        const size_t len = c < 0x80 ? 1 : (c >= 0xF0 ? 4 : (c >= 0xE0 ? 3 : 2));
        const std::string ch = in.typed.substr(i, len);
        i += len;
        if (allowed) {
            bool ok = len == 1;
            if (ok) {
                ok = false;
                for (const char* a = allowed; *a; ++a) ok = ok || *a == ch[0];
            }
            if (!ok) continue;
        }
        if (s->size() + ch.size() <= max_bytes) *s += ch;
    }
}

const char* difficulty_name(int d) {
    static const char* const names[] = {"Bronze", "Silber", "Gold", "Platin", "Niob"};
    return d >= 0 && d < 5 ? names[d] : "?";
}

}  // namespace

void Frontend::set_sessions(const std::vector<SessionRow>& rows) {
    // Auswahl über die Kennung behalten, wenn die Liste neu kommt.
    uint32_t keep = session_sel_ >= 0 && size_t(session_sel_) < sessions_.size() ? sessions_[size_t(session_sel_)].listing_id
                                                                                  : 0;
    sessions_ = rows;
    session_sel_ = -1;
    for (size_t i = 0; i < sessions_.size(); ++i)
        if (keep && sessions_[i].listing_id == keep) session_sel_ = int(i);
    if (session_scroll_ > int(sessions_.size())) session_scroll_ = 0;
}

void Frontend::open_net_panel(NetPanel p) {
    net_panel_ = p;
    ui_->set_popup(0);
}

void Frontend::start_multiplayer_hero(const MultiplayerChoice& c, bool underworld) {
    mp_pending_ = c;
    // Im Mehrspieler immer die acht Figuren des Addons; das Spiegelbild zeigt den Ancaria-Feldzug an.
    open_hero(true, !underworld);
}

void Frontend::frame_multiplayer(Ui& ui) {
    const bool uw = look_ == Look::Underworld;
    const UiInput& in = ui.input();
    const bool list = net_panel_ == NetPanel::List;
    if (ui.renderer() && assets_) {
        draw_background(ui, uw ? kBgOptionsUw : kBgOptionsSacred);
        ui.image(assets_->background(uw ? kBgOptionsUw : kBgOptionsSacred).tex, RectI{0, 0, 1024, 768},
                 RectF{0, 0, 1024, 768});
    }
    ui.fill(RectF{44, 64, 936, 424}, 0xa8000000u);
    draw_frame(ui, RectF{64, 84, 896, 384});
    draw_title_bar(ui, 412, 32, 200, "Spielsuche");

    // Spalten
    TextStyle head = style_font1();
    head.color = 0xfff5c047u;
    const float base = 112;
    ui.text("Sitzung", head, 84, base, TextAlign::Left);
    ui.text("Spieler", head, 560, base, TextAlign::Center);
    ui.text("Feldzug", head, 660, base, TextAlign::Center);
    ui.text("Schwierigkeit", head, 790, base, TextAlign::Center);
    ui.text("Ping", head, 936, base, TextAlign::Right);
    ui.fill(RectF{76, base + 6, 872, 1}, 0x80f5c047u);

    // Tastatur: Pfeile wählen, die Liste rollt mit.
    const int n = int(sessions_.size());
    if (list && n > 0) {
        if (in.key_down) session_sel_ = session_sel_ < 0 ? 0 : (std::min)(n - 1, session_sel_ + 1);
        if (in.key_up) session_sel_ = session_sel_ < 0 ? 0 : (std::max)(0, session_sel_ - 1);
    }
    if (session_sel_ >= 0) {
        if (session_sel_ < session_scroll_) session_scroll_ = session_sel_;
        if (session_sel_ >= session_scroll_ + kMpVisibleRows) session_scroll_ = session_sel_ - kMpVisibleRows + 1;
    }
    bool join_now = false;
    TextStyle row = style_font1();
    for (int k = 0; k < kMpVisibleRows && session_scroll_ + k < n; ++k) {
        const int i = session_scroll_ + k;
        const SessionRow& s = sessions_[size_t(i)];
        const RectF r = mp_row_rect(k);
        const bool hover = list && ui.hover(r) && !ui.blocked();
        if (hover && in.mouse_pressed && !ui.click_used()) {
            ui.use_click();
            // Zweimal rasch auf dieselbe Zeile: beitreten.
            if (session_sel_ == i && clock_ - last_row_click_ < 0.4) join_now = true;
            session_sel_ = i;
            last_row_click_ = clock_;
        }
        if (i == session_sel_) ui.fill(r, 0x70b08a2cu);
        else if (hover) ui.fill(r, 0x30ffffffu);
        row.color = !s.compatible ? 0xff7f7f7fu : (i == session_sel_ ? 0xffffff80u : 0xffffffffu);
        const float y = r.y + 19;
        ui.text(s.name, row, 84, y, TextAlign::Left);
        ui.text(std::to_string(s.players) + " / " + std::to_string(s.max_players), row, 560, y, TextAlign::Center);
        ui.text(s.underworld ? "Unterwelt" : "Ancaria", row, 660, y, TextAlign::Center);
        ui.text(difficulty_name(s.difficulty), row, 790, y, TextAlign::Center);
        ui.text(s.ping_ms >= 0 ? std::to_string(s.ping_ms) + " ms" : "-", row, 936, y, TextAlign::Right);
    }
    if (n == 0) {
        TextStyle st = style_font3();
        st.color = 0xffc6cabbu;
        ui.text("Keine Sitzungen gefunden.", st, 512, 280, TextAlign::Center);
        TextStyle hint = style_font1();
        hint.color = 0xffa8a898u;
        ui.text("Erstelle eine eigene Sitzung oder verbinde dich direkt mit einer Adresse.", hint, 512, 310,
                TextAlign::Center);
    } else if (n > kMpVisibleRows) {
        TextStyle hint = style_font7();
        hint.color = 0xffa8a898u;
        ui.text(std::to_string(session_scroll_ + 1) + " bis " +
                    std::to_string((std::min)(n, session_scroll_ + kMpVisibleRows)) + " von " + std::to_string(n),
                hint, 936, 462, TextAlign::Right);
    }

    // Master-Server und Zustand
    TextStyle info = style_font1();
    info.color = 0xffe8e0c8u;
    ui.text(master_label_, info, 84, 530, TextAlign::Left);
    TextStyle status = style_font1();
    status.color = 0xffffff80u;
    ui.text(net_status_, status, 84, 552, TextAlign::Left);
    // Eigener Name
    ui.text("Dein Name", info, 84, 590, TextAlign::Left);
    if (list) edit_text(in, &player_name_, 24);
    draw_field(ui, RectF{224, 572, 264, 24}, player_name_, list && std::fmod(clock_, 0.6) < 0.3);

    const bool can_join = list && session_sel_ >= 0 && sessions_[size_t(session_sel_)].compatible;
    const WidgetResult refresh = button(ui, kIdMpRefresh, mp_refresh_rect(), "Aktualisieren", list);
    const WidgetResult direct = button(ui, kIdMpDirect, mp_direct_rect(), "Direkt verbinden", list);
    const WidgetResult create = button(ui, kIdMpCreate, mp_create_rect(), "Sitzung erstellen", list);
    const WidgetResult back = button(ui, kIdMpBack, mp_back_rect(), text("UI_NET_BACK"), list);
    const WidgetResult join = button(ui, kIdMpJoin, mp_join_rect(), "Beitreten", can_join);

    if (!list) {
        frame_net_panel(ui);
        return;
    }
    if (refresh.clicked) {
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::RefreshSessions;
        emit(e);
        net_status_ = "Liste wird geholt ...";
    }
    if (direct.clicked) open_net_panel(NetPanel::Direct);
    if (create.clicked) open_net_panel(NetPanel::Create);
    if ((join.clicked || join_now || (in.key_enter && can_join)) && can_join) {
        const SessionRow& s = sessions_[size_t(session_sel_)];
        MultiplayerChoice c;
        c.mode = MultiplayerChoice::Mode::Join;
        c.address = s.address;
        c.listing_id = s.listing_id;
        c.player_name = player_name_;
        start_multiplayer_hero(c, s.underworld);
        return;
    }
    if (back.clicked || in.key_escape) open(Screen::MpMenu);
}

void Frontend::frame_net_panel(Ui& ui) {
    const UiInput& in = ui.input();
    const bool create = net_panel_ == NetPanel::Create;
    ui.fill(RectF{-2000, -2000, 5024, 4768}, 0x60000000u);
    ui.fill(RectF{236, 204, 552, 328}, 0xe8000000u);
    draw_frame(ui, RectF{256, 224, 512, 288});
    TextStyle title = style_font3();
    ui.text(create ? "Sitzung erstellen" : "Direkt verbinden", title, 512, 250, TextAlign::Center);
    TextStyle label = style_font1();
    label.color = 0xffe8e0c8u;
    const bool caret = std::fmod(clock_, 0.6) < 0.3 && ui.popup() == 0;
    std::vector<std::string> max_items, campaigns = {"Ancaria", "Unterwelt"}, diffs;
    if (create) {
        for (int k = 2; k <= 16; ++k) max_items.push_back(std::to_string(k));
        for (int k = 0; k < 2; ++k) diffs.push_back(difficulty_name(k));
        ui.text("Name", label, 280, 280, TextAlign::Left);
        if (ui.popup() == 0) edit_text(in, &create_name_, 32);
        draw_field(ui, RectF{440, 262, 300, 24}, create_name_, caret);
        ui.text("Max. Spieler", label, 280, 322, TextAlign::Left);
        combo(ui, kIdMpMax, mp_create_max_bar(), max_items, create_max_);
        ui.text("Feldzug", label, 280, 368, TextAlign::Left);
        combo(ui, kIdMpCampaign, mp_create_campaign_bar(), campaigns, create_campaign_);
        ui.text("Schwierigkeit", label, 280, 414, TextAlign::Left);
        combo(ui, kIdMpDifficulty, mp_create_difficulty_bar(), diffs, create_difficulty_);
    } else {
        ui.text("Adresse des Hosts (IP:Port)", label, 280, 300, TextAlign::Left);
        edit_text(in, &direct_addr_, 64, "0123456789.:abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-");
        draw_field(ui, RectF{280, 316, 464, 24}, direct_addr_, caret);
        TextStyle hint = style_font7();
        hint.color = 0xffa8a898u;
        ui.text("Ohne Port gilt 26180. Wer hostet, gibt diesen UDP-Port im Router frei.", hint, 280, 380,
                TextAlign::Left);
    }
    const bool ready = create || !direct_addr_.empty();
    const WidgetResult cancel = button(ui, kIdMpPanelCancel, mp_panel_cancel_rect(), text("UI_CANCEL"));
    const WidgetResult ok = button(ui, kIdMpPanelOk, mp_panel_ok_rect(), create ? "Weiter" : "Verbinden", ready);
    if (create) {
        combo_popup(ui, kIdMpMax, mp_create_max_bar(), max_items, &create_max_);
        combo_popup(ui, kIdMpCampaign, mp_create_campaign_bar(), campaigns, &create_campaign_);
        combo_popup(ui, kIdMpDifficulty, mp_create_difficulty_bar(), diffs, &create_difficulty_);
    }
    if ((ok.clicked || (in.key_enter && ui.popup() == 0)) && ready) {
        MultiplayerChoice c;
        c.player_name = player_name_;
        net_panel_ = NetPanel::List;
        if (create) {
            c.mode = MultiplayerChoice::Mode::Host;
            c.session_name = create_name_.empty() ? std::string("Sacred") : create_name_;
            c.max_players = 2 + create_max_;
            start_multiplayer_hero(c, create_campaign_ == 1);
        } else {
            c.mode = MultiplayerChoice::Mode::Join;
            c.address = direct_addr_;
            start_multiplayer_hero(c, false);
        }
        return;
    }
    if (cancel.clicked || (in.key_escape && ui.popup() == 0)) net_panel_ = NetPanel::List;
}

}  // namespace sacred
