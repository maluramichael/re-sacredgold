#include "net_play.h"

#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app.h"
#include "assets/vfs.h"
#include "core/background.h"
#include "core/log.h"
#include "game/form_change.h"
#include "game/start.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "mods/mod_set.h"
#include "net/protocol.h"
#include "ui/text.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

constexpr double kBubbleSeconds = 7.0;  // Chat über dem Kopf
constexpr double kChatSeconds = 20.0;   // Zeilen im Verlauf unten links
constexpr size_t kChatLines = 7;

void remove_last_utf8(std::string* s) {
    if (s->empty()) return;
    size_t cut = s->size() - 1;
    while (cut > 0 && (static_cast<unsigned char>((*s)[cut]) & 0xC0) == 0x80) --cut;
    s->resize(cut);
}

}  // namespace

NetPlay::NetPlay(const Vfs& vfs, const UiSettings& settings) {
    master_text_ = arg_value("-master") ? arg_value("-master") : settings.master_server;
    if (!master_text_.empty() && !net::parse_address(master_text_, net::kDefaultMasterPort, &master_, &master_error_))
        log_line("Mehrspieler: Master-Server \"%s\" ungültig: %s", master_text_.c_str(), master_error_.c_str());
    if (const char* b = arg_value("-bind")) {
        if (!net::parse_ipv4(b, &bind_.ip)) log_line("Mehrspieler: -bind \"%s\" ist keine IPv4-Adresse", b);
    } else if (background_mode()) {
        bind_.ip = 0x7f000001u;  // Hintergrundmodus: nur 127.0.0.1, keine Firewall-Abfrage
    }
    port_ = uint16_t(settings.net_port > 0 && settings.net_port < 65536 ? settings.net_port : net::kDefaultGamePort);
    if (const char* p = arg_value("-port")) {
        const int v = std::atoi(p);
        if (v > 0 && v < 65536) port_ = uint16_t(v);
    }
    match_report_ = settings.match_report || arg_flag("-matchreport");
    player_name_ = arg_value("-name") ? arg_value("-name") : settings.player_name;
    std::vector<std::string> mods;
    for (const ModInfo& m : vfs.mods().mods()) mods.push_back(m.folder + " " + m.version);
    mod_hash_ = net::mod_list_hash(mods);
    log_line("Mehrspieler: %s, Sockets an %s, Port %u, Mods %zu (Prüfsumme %08x)", master_label().c_str(),
             bind_.ip_string().c_str(), unsigned(port_), mods.size(), mod_hash_);
}

NetPlay::~NetPlay() {
    host_world_.reset();
    client_world_.reset();  // ohne detach: die GameSession kann schon weg sein
    leave(now_);
}

void NetPlay::drop_world() {
    if (client_world_) client_world_->detach();
    client_world_.reset();
    host_world_.reset();
}

uint32_t NetPlay::seed() {
    return uint32_t(high_res_counter()) ^ (process_id() << 16) ^ (++seed_counter_ * 0x9e3779b9u);
}

std::string NetPlay::master_label() const {
    if (master_.valid()) {
        const std::string seen = master_.to_string();
        return "Master-Server: " + master_text_ + (seen != master_text_ ? " (" + seen + ")" : std::string());
    }
    if (!master_error_.empty()) return "Master-Server ungültig: " + master_error_;
    return "Master-Server: noch nicht festgelegt (sacred.ini master_server = host:port oder -master)";
}

net::NetIdentity NetPlay::identity(uint32_t hero_class) const {
    net::NetIdentity id;
    id.hero_class = hero_class;
    id.name = player_name_.empty() ? "Held" : player_name_;
    id.mod_hash = mod_hash_;
    return id;
}

void NetPlay::open_client_socket() {
    if (client_sock_ && client_sock_->is_open()) return;
    client_sock_ = std::make_unique<net::UdpSocket>();
    net::NetAddress b = bind_;
    b.port = 0;
    std::string err;
    if (!client_sock_->open(b, &err)) log_line("Mehrspieler: Socket nicht geöffnet: %s", err.c_str());
}

void NetPlay::system_line(const std::string& text, double now) {
    ChatLine l;
    l.text = text;
    l.at = now;
    chat_.push_back(l);
    while (chat_.size() > 32) chat_.pop_front();
    log_line("Mehrspieler: %s", text.c_str());
}

void NetPlay::refresh_sessions(double now) {
    if (!master_.valid()) return;
    open_client_socket();
    if (!browser_) browser_ = std::make_unique<net::SessionBrowser>(*client_sock_, master_, mod_hash_, seed());
    browser_->refresh(now);
}

void NetPlay::menu_frame(double now, Frontend& fe) {
    now_ = now;
    fe.set_master_label(master_label());
    if (fe.player_name().empty() && !player_name_.empty()) fe.set_player_name(player_name_);
    if (!fe.player_name().empty()) player_name_ = fe.player_name();
    if (joining_) {
        fe.set_net_status("Verbinde mit " + (client_ ? client_->host().to_string() : std::string()) + " ...");
        return;
    }
    if (!browser_) {
        if (!master_.valid()) fe.set_net_status("Ohne Master-Server: \"Direkt verbinden\" mit IP:Port des Hosts.");
        return;
    }
    browser_->update(now);
    std::vector<SessionRow> rows;
    for (const net::BrowserEntry& e : browser_->entries()) {
        SessionRow r;
        r.name = e.listing.name;
        r.address = e.address.to_string();
        r.players = e.listing.players;
        r.max_players = e.listing.max_players;
        r.underworld = e.listing.campaign == 1;
        r.difficulty = e.listing.difficulty;
        r.ping_ms = e.ping_ms >= 0 ? int(std::lround(e.ping_ms)) : -1;
        r.compatible = e.compatible;
        r.listing_id = e.listing.id;
        rows.push_back(r);
    }
    fe.set_sessions(rows);
    if (fe.net_status().empty() || fe.net_status().find("Liste") == 0 || fe.net_status().find("Master") == 0)
        fe.set_net_status(browser_->status() == net::SessionBrowser::Status::Done
                              ? "Liste: " + browser_->status_text()
                              : "Master-Server: " + browser_->status_text());
}

bool NetPlay::start_host(const game::HeroChoice& h, const MultiplayerChoice& c, double now, std::string* msg) {
    leave(now);
    now_ = now;
    host_sock_ = std::make_unique<net::UdpSocket>();
    net::NetAddress b = bind_;
    b.port = port_;
    std::string err;
    if (!host_sock_->open(b, &err)) {
        *msg = "Sitzung nicht geöffnet, UDP-Port " + std::to_string(port_) + " belegt oder gesperrt (" + err + ")";
        host_sock_.reset();
        system_line(*msg, now);
        return false;
    }
    net::SessionSettings ss;
    ss.name = c.session_name.empty() ? "Sacred" : c.session_name;
    ss.max_players = (std::max)(2, (std::min)(net::kMaxPlayersLimit, c.max_players));
    ss.underworld = h.underworld;
    ss.difficulty = h.difficulty;
    ss.world_class = h.hero_class;
    if (!c.player_name.empty()) player_name_ = c.player_name;
    host_ = std::make_unique<net::NetHost>(*host_sock_, ss, identity(h.hero_class), seed());
    if (master_.valid()) host_->set_master(master_);
    match_ = net::MatchMeter();
    underworld_ = h.underworld;
    session_name_ = ss.name;
    char line[200];
    std::snprintf(line, sizeof(line), "Sitzung \"%s\" offen auf UDP %s, bis %d Spieler%s", ss.name.c_str(),
                  host_sock_->local_address().to_string().c_str(), ss.max_players,
                  master_.valid() ? ", melde beim Master-Server an" : " (ohne Master-Server)");
    system_line(line, now);
    return true;
}

bool NetPlay::start_join(const game::HeroChoice& h, const MultiplayerChoice& c, double now, std::string* msg) {
    leave(now);
    now_ = now;
    net::NetAddress addr;
    std::string err;
    if (!net::parse_address(c.address, net::kDefaultGamePort, &addr, &err)) {
        *msg = "Adresse \"" + c.address + "\": " + err;
        return false;
    }
    open_client_socket();
    if (!client_sock_->is_open()) {
        *msg = "Socket nicht geöffnet";
        return false;
    }
    if (!c.player_name.empty()) player_name_ = c.player_name;
    client_ = std::make_unique<net::NetClient>(*client_sock_, addr, identity(h.hero_class), seed());
    if (c.listing_id && master_.valid()) client_->set_introduction(master_, c.listing_id);
    joining_ = true;
    join_hero_ = h;
    system_line("Verbinde mit " + addr.to_string(), now);
    return true;
}

int NetPlay::poll_join(double now, game::HeroChoice* h, std::string* msg) {
    (void)now;
    if (!joining_ || !client_) return 0;
    if (client_->connected()) {
        *h = join_hero_;
        const net::SessionSettings& ss = client_->session();
        h->world_class = ss.world_class;
        h->underworld = ss.underworld;
        h->difficulty = ss.difficulty;
        underworld_ = ss.underworld;
        session_name_ = ss.name;
        joining_ = false;
        return 1;
    }
    if (client_->state() == net::NetClient::State::Refused || client_->state() == net::NetClient::State::Failed ||
        client_->state() == net::NetClient::State::Closed) {
        *msg = client_->failure();
        client_.reset();
        joining_ = false;
        return -1;
    }
    return 0;
}

void NetPlay::cancel_join(double now) {
    if (client_) client_->disconnect(now);
    client_.reset();
    joining_ = false;
}

void NetPlay::handle_events(const std::vector<net::NetEvent>& events, double now) {
    for (const net::NetEvent& e : events) {
        using K = net::NetEvent::Kind;
        switch (e.kind) {
            case K::Connected:
                system_line("Verbunden mit der Sitzung \"" + e.text + "\" als Spieler " + std::to_string(e.player),
                            now);
                break;
            case K::Refused:
                system_line("Abgewiesen: " + e.text, now);
                break;
            case K::Failed:
                system_line("Verbindung: " + e.text, now);
                break;
            case K::ConnectionLost:
                system_line("Verbindung unterbrochen: " + e.text, now);
                break;
            case K::Reconnected:
                system_line("Wieder verbunden", now);
                break;
            case K::Joined:
                system_line(e.name + " ist dabei", now);
                break;
            case K::Left:
                system_line((e.name.empty() ? "Ein Spieler" : e.name) + ": " + e.text, now);
                break;
            case K::MasterRegistered:
                system_line("Beim Master-Server angemeldet (Kennung " + e.text + ")", now);
                break;
            case K::MasterRefused:
                system_line("Master-Server lehnt ab: " + e.text, now);
                break;
            case K::Chat: {
                ChatLine l;
                l.who = e.name;
                l.text = e.text;
                l.at = now;
                l.player = e.player;
                chat_.push_back(l);
                while (chat_.size() > 32) chat_.pop_front();
                bubbles_[e.player] = l;
                log_line("Chat %s: %s", e.name.c_str(), e.text.c_str());
                break;
            }
        }
    }
}

void NetPlay::update(double now) {
    now_ = now;
    if (host_) {
        host_->update(now);
        match_.update(*host_, now);
        handle_events(host_->take_events(), now);
    }
    if (client_) {
        client_->update(now);
        handle_events(client_->take_events(), now);
    }
    match_sender_.pump(now);
    report_performance();
}

// Once per hosted session, before it closes. A hidden run may only reach a lobby server on this computer.
void NetPlay::send_match_report(double now) {
    re::match::Record record;
    if (!match_.record(*host_, RESACRED_VERSION, &record)) return;
    const bool local = (master_.ip >> 24) == 127;
    match_sender_.start(record, {match_report_, background_mode() && !local}, master_.ip, master_.port, now,
                        [](const std::string& line) { log_line("%s", line.c_str()); });
}

void NetPlay::report_performance() {
    if (!perf_) return;
    std::vector<std::string> names;
    const auto peer = [&](const std::string& name, double rtt) {
        perf_->peer(name, rtt < 0 ? -1.0 : rtt * 1000.0);
        names.push_back(name);
    };
    if (host_) {
        for (const net::RemotePlayer& p : host_->players()) {
            // Players without a name all get the same one, so a second one carries its number.
            const bool taken = std::find(names.begin(), names.end(), p.name) != names.end();
            peer(taken ? p.name + " (" + std::to_string(p.id) + ")" : p.name, p.rtt);
        }
    } else if (client_) {
        peer("", client_->connected() ? client_->rtt() : -1.0);
    }
    if (host_ || client_) {
        const net::ConnectionStats s = host_ ? host_->stats() : client_->stats();
        perf_->packets(s.sent, s.received);
        for (const std::string& old : perf_peers_)
            if (std::find(names.begin(), names.end(), old) == names.end()) perf_->drop_peer(old);
    } else {
        perf_->no_network();
    }
    perf_peers_ = std::move(names);
}

const game::HeroSetup& NetPlay::class_setup(game::GameSession& s, uint32_t hero_class) {
    auto it = setups_.find(hero_class);
    if (it != setups_.end()) return it->second;
    game::HeroSetup hs = game::make_hero_setup(s.data(), hero_class, underworld_);
    if (hs.model.empty()) hs = s.hero_setup();
    return setups_.emplace(hero_class, hs).first->second;
}

void NetPlay::enter_game(game::GameSession& s, scene::ActorModels& models, TextureLookup& lookup,
                         scene::TexturePages& pages) {
    figures_ = std::make_unique<scene::PlayerFigures>(s, models, lookup, pages);
    anim_.clear();
    setups_.clear();
    if (client_ && client_->connected()) {
        // Spieler stellen sich neben den Startpunkt (der Host steht darauf), Spieler n 2n Zellen daneben.
        const int id = (std::max)(1, int(client_->local_id()));
        const game::CellPos st = s.start_cell();
        const game::CellPos tries[4] = {{st.x + 2 * id, st.y + 2, st.floor},
                                        {st.x - 2 * id, st.y + 2, st.floor},
                                        {st.x + 2 * id, st.y, st.floor},
                                        {st.x, st.y + 2 * id, st.floor}};
        for (const game::CellPos& c : tries)
            if (s.game().walk_to_cell(c)) {
                log_line("Mehrspieler: Spieler %d geht neben den Startpunkt (%d, %d)", id, c.x, c.y);
                break;
            }
    }
}

void NetPlay::world_frame(game::GameSession& s, interact::Interaction* in, double now, double dt) {
    if (!s.has_combat()) return;
    if (host_) {
        if (!host_world_) host_world_ = std::make_unique<coop::HostWorld>(*host_, s);
        host_world_->set_interaction(in);
        host_world_->frame(now);
    } else if (client_) {
        if (!client_world_ && client_->connected()) client_world_ = std::make_unique<coop::ClientWorld>(*client_, s);
        if (client_world_) {
            client_world_->set_interaction(in);
            client_world_->frame(now, dt);
        }
    }
}

void NetPlay::game_frame(game::GameSession& s, double now, double cache_time, double dt, const game::View& v,
                         std::vector<scene::SceneObject>& objects) {
    if (!host_ && !client_) return;
    const net::HeroNetState me = coop::hero_state(s);
    const net::HeroLook look = coop::hero_look(s);
    if (host_) {
        host_->set_local_state(me);
        host_->set_local_look(look);
    }
    if (client_) {
        client_->set_local_state(me);
        client_->set_local_look(look);
    }
    forms_.begin();
    figures_now_.clear();
    figure_ids_.clear();
    const std::vector<net::RemotePlayer>& players = host_ ? host_->players() : client_->players();
    for (const net::RemotePlayer& p : players) {
        net::HeroNetState st;
        double speed = 0;
        if (!p.has_state || !p.states.sample(now, &st, &speed)) continue;
        const game::HeroSetup& hs = class_setup(s, p.hero_class);
        scene::RemoteFigure f;
        forms_.hero(s, p.id, p.hero_class, st);
        const uint32_t type = coop::shown_type(p.hero_class, st);
        const game::ActorType& t = s.types().get(int32_t(type));
        f.model = type == p.hero_class ? hs.model : t.model;
        f.pieces = hero_outfit(s.data().items, type, p.look.worn);
        f.weapon_class = motion_weapon_class(s.data().weapons, type, p.look.worn);
        const double part = coop::change_part(st);
        if (part >= 0) {
            f.art_slot = game::kChangeSlot;
            f.art_part = part;
        }
        f.texture = t.texture ? int(t.texture) : -1;
        f.x = st.x;
        f.y = st.y;
        // NOLINTNEXTLINE(bugprone-signed-char-misuse): das Stockwerk ist eine Zahl mit Vorzeichen, kein Zeichen.
        f.floor = st.floor;
        net::dir_from_heading(st.heading, &f.dir_x, &f.dir_y);
        const bool running = st.gait != uint8_t(game::Gait::Stand) || speed > 40;
        FigureAnim& a = anim_[p.id];
        a.clip += dt * hs.clip_rate;
        f.running = running;
        f.clip_time = a.clip;
        figures_now_.push_back(f);
        figure_ids_.push_back(p.id);
    }
    forms_.end();
    if (figures_) figures_->collect(v, cache_time, figures_now_, objects);
}

void NetPlay::draw_overlay(Renderer& r, Ui& ui, const UiScale& us, game::GameSession& s, const game::View& v,
                           double now) {
    if (!host_ && !client_) return;
    const float sc = us.scale;
    TextPainter& tp = ui.painter();
    TextStyle name = style_font1();
    name.outline = 0xe0000000u;
    name.outline_width = 1.5f;
    name.color = 0xffffe8a0u;
    TextStyle bubble = name;
    bubble.color = 0xffffffffu;
    const int own_id = host_ ? 0 : (client_ ? int(client_->local_id()) : 0);
    auto draw_head = [&](double sx, double sy, const std::string& who, int id) {
        tp.draw(&r, who, name, sc, float(sx), float(std::floor(sy)), TextAlign::Center);
        auto it = bubbles_.find(id);
        if (it != bubbles_.end() && now - it->second.at < kBubbleSeconds) {
            const float a = float((std::min)(1.0, (kBubbleSeconds - (now - it->second.at)) / 1.0));
            const float w = tp.width(it->second.text, bubble, sc);
            const float by = float(std::floor(sy - 22 * sc));
            r.fill_rect(RectF{float(sx) - w / 2 - 6 * sc, by - 17 * sc, w + 12 * sc, 23 * sc},
                        (uint32_t(0xa0 * a) << 24), BlendMode::Alpha);
            tp.draw(&r, it->second.text, bubble, sc, float(sx), by, TextAlign::Center, a);
        }
    };
    // Eigener Held und die anderen.
    {
        const game::Hero& h = s.game().hero();
        double sx = 0, sy = 0;
        scene::hero_head_point(s, v, h.x, h.y, h.floor, &sx, &sy);
        draw_head(sx, sy, player_name_.empty() ? "Held" : player_name_, own_id);
    }
    const std::vector<net::RemotePlayer>& players = host_ ? host_->players() : client_->players();
    for (size_t i = 0; i < figures_now_.size() && figures_; ++i) {
        double sx = 0, sy = 0;
        if (!figures_->head_point(v, figures_now_[i], &sx, &sy)) continue;
        std::string who;
        for (const net::RemotePlayer& p : players)
            if (p.id == figure_ids_[i]) who = p.name;
        draw_head(sx, sy, who, figure_ids_[i]);
    }

    // Zustand oben links.
    TextStyle info = style_font1();
    info.outline = 0xc0000000u;
    info.outline_width = 1.2f;
    info.color = 0xffe8e0c8u;
    char line[200];
    if (host_) {
        std::snprintf(line, sizeof(line), "Mehrspieler: Sitzung \"%s\", %d von %d Spielern%s", session_name_.c_str(),
                      host_->player_count(), host_->session().max_players,
                      host_->registered() ? ", in der Spielsuche" : "");
    } else {
        const double rtt = client_->rtt();
        std::snprintf(line, sizeof(line), "Mehrspieler: \"%s\" bei %s, %s%s", session_name_.c_str(),
                      client_->host().to_string().c_str(), client_->state_text(),
                      rtt >= 0 ? (", Ping " + std::to_string(int(std::lround(rtt * 1000))) + " ms").c_str() : "");
    }
    tp.draw(&r, line, info, sc, 12 * sc, 22 * sc, TextAlign::Left);

    // Chatverlauf unten links, darunter die Eingabe.
    TextStyle chat = style_font1();
    chat.outline = 0xd0000000u;
    chat.outline_width = 1.2f;
    std::vector<const ChatLine*> show;
    for (auto it = chat_.rbegin(); it != chat_.rend() && show.size() < kChatLines; ++it)
        if (chat_open_ || now - it->at < kChatSeconds) show.push_back(&*it);
    const float step = 21 * sc;
    float y = float(v.height) - 56 * sc;
    for (const ChatLine* l : show) {
        const float a = chat_open_ ? 1.0f : float((std::min)(1.0, (kChatSeconds - (now - l->at)) / 2.0));
        chat.color = l->player < 0 ? 0xffb8c8e0u : 0xffffffffu;
        const std::string text = l->player < 0 ? l->text : l->who + ": " + l->text;
        tp.draw(&r, text, chat, sc, 14 * sc, y, TextAlign::Left, a);
        y -= step;
    }
    if (chat_open_) {
        const float h = 26 * sc, top = float(v.height) - 40 * sc;
        r.fill_rect(RectF{8 * sc, top, 620 * sc, h}, 0xb0000000u, BlendMode::Alpha);
        chat.color = 0xffffff80u;
        const bool caret = std::fmod(now, 0.6) < 0.3;
        tp.draw(&r, "Sagen: " + chat_input_ + (caret ? "_" : ""), chat, sc, 14 * sc, top + 19 * sc, TextAlign::Left);
    }
}

bool NetPlay::chat_input(const UiInput& in) {
    if (!host_ && !client_) return false;
    if (!chat_open_) {
        if (!in.key_enter) return false;
        chat_open_ = true;
        chat_input_.clear();
        return true;
    }
    if (in.key_backspace) remove_last_utf8(&chat_input_);
    for (char c : in.typed)
        if (chat_input_.size() < net::kMaxChatBytes) chat_input_ += c;
    if (in.key_escape) {
        chat_open_ = false;
        return true;
    }
    if (in.key_enter) {
        if (!chat_input_.empty()) say(chat_input_);
        chat_open_ = false;
    }
    return true;
}

void NetPlay::say(const std::string& text) {
    if (host_)
        host_->send_chat(text);
    else if (client_)
        client_->send_chat(text);
}

void NetPlay::leave(double now) {
    drop_world();
    if (host_) {
        send_match_report(now);
        host_->close(now);
        system_line("Sitzung beendet", now);
    }
    if (client_) client_->disconnect(now);
    host_.reset();
    client_.reset();
    host_sock_.reset();
    browser_.reset();
    client_sock_.reset();
    figures_.reset();
    figures_now_.clear();
    figure_ids_.clear();
    bubbles_.clear();
    anim_.clear();
    forms_ = coop::RemoteForms();
    joining_ = false;
    chat_open_ = false;
}

}  // namespace sacred
