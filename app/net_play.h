#pragma once
// Mehrspieler in sacred.exe (Meilenstein 17, Paket net, docs/module-net.md "Integration"): verbindet engine/net
// (Host, Spieler, Spielsuche) mit der Sitzung von app/game_shell.cpp. Hält die Sockets, füllt die Spielsuche des
// Frontends, wartet beim Beitreten auf das Welcome des Hosts, überträgt die Lage des eigenen Helden, zeigt die
// anderen Helden als Modelle mit Namen und führt den Chat (Enter öffnet die Eingabe).
//
// Einstellungen: sacred.ini master_server, player_name, net_port (ui/settings.h); Optionen -master host:port,
// -name NAME, -port N, -bind IP. Im Hintergrundmodus (SACRED_BACKGROUND=1) binden die Sockets ohne -bind an
// 127.0.0.1: Testläufe öffnen so nichts nach außen und lösen keine Firewall-Abfrage aus.
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "coop/net_world.h"
#include "coop/remote_forms.h"
#include "game/session.h"
#include "net/browser.h"
#include "net/match_meter.h"
#include "net/peers.h"
#include "net/udp_socket.h"
#include "re/match_sender.h"
#include "re/perf.h"
#include "scene/player_figures.h"
#include "ui/frontend.h"
#include "ui/settings.h"

namespace sacred {

class Vfs;
class Renderer;
namespace interact {
class Interaction;
}
class Ui;
class TextureLookup;
namespace scene {
class ActorModels;
class TexturePages;
}  // namespace scene

class NetPlay {
public:
    NetPlay(const Vfs& vfs, const UiSettings& settings);
    ~NetPlay();

    std::string master_label() const;
    const std::string& player_name() const { return player_name_; }
    bool in_session() const { return host_ || (client_ && client_->connected()); }
    bool joining() const { return joining_; }
    // Verbunden als Mitspieler eines fremden Hosts (der Auto-Save speichert dann nie, flow/autosave.h).
    bool is_guest() const { return !host_ && client_ && client_->connected(); }

    // Menü: Liste beim Master anfordern, je Bild die Spielsuche füllen.
    void refresh_sessions(double now);
    void menu_frame(double now, Frontend& fe);

    // Host: Socket an bind:port öffnen, Sitzung anlegen, beim Master anmelden. false mit Meldung (das Spiel
    // läuft dann allein).
    bool start_host(const game::HeroChoice& h, const MultiplayerChoice& c, double now, std::string* msg);
    // Spieler: verbinden; das Spiel startet erst, wenn poll_join 1 meldet.
    bool start_join(const game::HeroChoice& h, const MultiplayerChoice& c, double now, std::string* msg);
    // 0 wartet, 1 angenommen (h mit Feldzug, Schwierigkeit und Klasse des Hosts für die Welt), -1 gescheitert.
    int poll_join(double now, game::HeroChoice* h, std::string* msg);
    void cancel_join(double now);

    // Je Durchlauf der Hauptschleife (alle Zustände): Pakete annehmen und senden.
    void update(double now);
    // Latency per player and packet totals go to this display, owned by the caller.
    void set_performance(re::perf::Display* display) { perf_ = display; }
    // Nach dem Laden: Figuren anlegen, Spieler stellen sich neben den Startpunkt.
    void enter_game(game::GameSession& s, scene::ActorModels& models, TextureLookup& lookup,
                    scene::TexturePages& pages);
    // Je Spielbild nach GameSession::update, vor dem Zeichnen: gemeinsame Kreaturen (coop/net_world.h).
    void world_frame(game::GameSession& s, interact::Interaction* in, double now, double dt);
    // Je Spielbild: eigene Lage senden, die anderen als Objekte der Welt anfügen. now: Wanduhr des Netzes,
    // cache_time: Alter für den Modell-Cache (läuft über Sitzungen weiter).
    void game_frame(game::GameSession& s, double now, double cache_time, double dt, const game::View& v,
                    std::vector<scene::SceneObject>& objects);
    // Namen über den Köpfen, Chat, Zustand (nach dem Zeichnen der Welt).
    void draw_overlay(Renderer& r, Ui& ui, const UiScale& us, game::GameSession& s, const game::View& v, double now);
    // Chat-Eingabe: Enter öffnet und sendet, Esc schließt. true, wenn die Eingabe verbraucht wurde.
    bool chat_input(const UiInput& in);
    bool chat_open() const { return chat_open_; }
    void say(const std::string& text);
    // Changes of form of the other heroes: effects and sounds for the shell.
    coop::RemoteForms& forms() { return forms_; }
    // The campaign is over: a host who leaves now does not leave early (match report).
    void campaign_finished() { match_.campaign_finished(); }
    // Sitzung verlassen (Host beendet sie, Spieler trennt).
    void leave(double now);
    // Vor dem Ende der GameSession: die gemeinsamen Kreaturen hängen an ihr.
    void drop_world();

private:
    struct ChatLine {
        std::string who, text;
        double at = 0;
        int player = -1;  // -1: Meldung der Engine
    };
    struct FigureAnim {
        double clip = 0;
    };
    void open_client_socket();
    void report_performance();
    void send_match_report(double now);
    void handle_events(const std::vector<net::NetEvent>& events, double now);
    void system_line(const std::string& text, double now);
    const game::HeroSetup& class_setup(game::GameSession& s, uint32_t hero_class);
    net::NetIdentity identity(uint32_t hero_class) const;
    uint32_t seed();

    net::NetAddress master_;
    std::string master_text_;
    std::string master_error_;
    net::NetAddress bind_;
    uint16_t port_ = net::kDefaultGamePort;
    std::string player_name_;
    uint32_t mod_hash_ = 0;
    uint32_t seed_counter_ = 0;
    std::unique_ptr<net::UdpSocket> host_sock_, client_sock_;
    std::unique_ptr<net::NetHost> host_;
    std::unique_ptr<net::NetClient> client_;
    std::unique_ptr<net::SessionBrowser> browser_;
    std::unique_ptr<scene::PlayerFigures> figures_;
    std::unique_ptr<coop::HostWorld> host_world_;
    std::unique_ptr<coop::ClientWorld> client_world_;
    bool joining_ = false;
    game::HeroChoice join_hero_;
    bool underworld_ = false;
    std::string session_name_;
    coop::RemoteForms forms_;
    std::map<uint8_t, FigureAnim> anim_;
    std::map<uint32_t, game::HeroSetup> setups_;
    std::vector<scene::RemoteFigure> figures_now_;
    std::vector<uint8_t> figure_ids_;
    std::map<int, ChatLine> bubbles_;  // letzte Zeile je Spieler (über dem Kopf)
    std::deque<ChatLine> chat_;
    bool chat_open_ = false;
    std::string chat_input_;
    double now_ = 0;
    bool match_report_ = false;  // the player agreed to it
    net::MatchMeter match_;      // of the hosted session
    re::match::Sender match_sender_;
    re::perf::Display* perf_ = nullptr;
    std::vector<std::string> perf_peers_;  // names given to perf_ in the last report
};

}  // namespace sacred
