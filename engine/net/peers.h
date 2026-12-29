#pragma once
// Host und Spieler einer Mehrspieler-Sitzung (Paket net, docs/module-net.md). Der Ersteller ist Host und
// Autorität: er nimmt Spieler an (bis max_players mit sich selbst), vergibt Spielernummern, reicht Lagen und
// Chat weiter und meldet die Sitzung beim Master-Server an. Spieler verbinden sich direkt mit dem Host (Adresse
// aus der Spielsuche oder von Hand), schicken die Lage ihres Helden und bekommen die aller anderen.
//
// Beide arbeiten über DatagramTransport (UdpSocket oder im Test eine Verbindung im Speicher) und eine Uhr, die
// der Aufrufer in update(now) übergibt (Sekunden). Ohne Windows-Header, ohne Spielzustand: die Anwendung reicht
// HeroNetState hinein und holt RemotePlayer heraus.
//
// Zeitüberschreitung: nach ConnectionConfig::timeout (10 s) ohne Paket gilt ein Spieler als weg. Der Host hält
// seinen Platz 60 s lang frei; meldet der Spieler sich mit dem Wiederverbindungsschlüssel aus Welcome, bekommt er
// dieselbe Nummer zurück. Der Spieler versucht nach einer Zeitüberschreitung reconnect_window Sekunden lang,
// wieder hineinzukommen.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "net/connection.h"
#include "net/interpolation.h"
#include "net/protocol.h"
#include "net/udp_socket.h"

namespace sacred::net {

// Ein anderer Spieler, wie ihn diese Engine sieht.
struct RemotePlayer {
    uint8_t id = 0;
    uint32_t hero_class = 1;
    std::string name;
    StateBuffer states;  // geglättete Lage
    bool has_state = false;
    HeroLook look;    // what the hero wears
    double rtt = -1;  // Laufzeit (nur beim Host je Spieler bekannt)
};

struct NetEvent {
    enum class Kind : uint8_t {
        Connected,       // Spieler: angenommen (Welcome)
        Refused,         // Spieler: abgewiesen (text: Grund)
        Failed,          // Spieler: Host nicht erreichbar oder Verbindung endgültig verloren
        ConnectionLost,  // Spieler: Zeitüberschreitung, versucht wiederzuverbinden
        Reconnected,
        Joined,            // jemand ist da (player, text: Name)
        Left,              // jemand ist weg (player, text: Grund)
        Chat,              // player, text
        MasterRegistered,  // Host: beim Master angemeldet (text: Kennung)
        MasterRefused,     // Host: Master lehnt ab (text: Grund)
    };
    Kind kind = Kind::Chat;
    uint8_t player = 0;
    std::string name;  // Name des Spielers (Joined, Left, Chat)
    std::string text;
};

// Daten der Anwendung (MsgType::App); player ist beim Host der Absender, beim Spieler 0 (der Host).
struct AppMessage {
    uint8_t player = 0;
    std::vector<uint8_t> body;
};

// Wer diese Engine ist.
struct NetIdentity {
    uint32_t hero_class = 1;
    std::string name = "Held";
    uint32_t mod_hash = 0;
    uint32_t engine_version = kEngineNetVersion;
};

// Kleiner Zufallsgenerator (xorshift32) für Sitzungskennung, Schlüssel und Nonces; der Aufrufer gibt den Startwert
// (Uhr, Prozess), Tests einen festen.
class NetRandom {
public:
    explicit NetRandom(uint32_t seed) : s_(seed ? seed : 0x9e3779b9u) {}
    uint32_t next();
    uint32_t nonzero();

private:
    uint32_t s_;
};

// How many packets the players sent to the host and how many of them arrived.
struct PacketLoss {
    uint64_t expected = 0, arrived = 0;
    void add(const ConnectionStats& s) {
        expected += s.expected;
        arrived += s.arrived;
    }
};

class NetHost {
public:
    NetHost(DatagramTransport& t, const SessionSettings& session, const NetIdentity& me, uint32_t seed,
            const ConnectionConfig& cfg = ConnectionConfig());
    ~NetHost();

    // Master-Server (ungültige Adresse: keiner). Anmelden sofort, dann im Takt des Masters.
    void set_master(const NetAddress& master);
    void update(double now);
    void set_local_state(const HeroNetState& s) {
        local_ = s;
        have_local_ = true;
    }
    // What the own hero wears; goes out when it changes.
    void set_local_look(const HeroLook& look);
    void send_chat(const std::string& text);
    // Daten der Anwendung an einen Spieler; body höchstens kMaxDatagram - kHeaderSize.
    void send_app(uint8_t player, const std::vector<uint8_t>& body, bool reliable);
    std::vector<AppMessage> take_app() { return std::exchange(app_, {}); }
    size_t pending(uint8_t player) const;  // unbestätigte zuverlässige Nachrichten an ihn
    // Sitzung beenden: Disconnect an alle Spieler, beim Master abmelden.
    void close(double now);

    std::vector<NetEvent> take_events();
    const std::vector<RemotePlayer>& players() const { return players_; }
    int player_count() const { return int(clients_.size()) + 1; }
    ConnectionStats stats() const;  // summed over the players connected now
    // Unreliable packets of all players since the session opened, those who left included.
    PacketLoss packet_loss() const;
    LeaveReason last_leave() const { return last_leave_; }  // how the last player who left went
    const SessionSettings& session() const { return session_; }
    uint32_t session_id() const { return session_id_; }
    bool registered() const { return listing_id_ != 0; }
    uint32_t listing_id() const { return listing_id_; }
    NetAddress seen_address() const { return seen_; }
    double send_interval = 0.05;  // Lagen 20-mal je Sekunde

private:
    struct Client;
    struct Reserved {
        uint8_t id = 0;
        uint32_t token = 0;
        double until = 0;
    };
    void handle_game(const Datagram& d, double now);
    void handle_master(const Datagram& d, double now);
    void handle_hello(const NetAddress& from, const HelloMsg& m, double now);
    void handle_delivered(Client& c, const Delivered& msg, double now);
    void drop_client(size_t index, LeaveReason why, double now);
    void send_raw(const NetAddress& to, MsgType type, uint32_t session, const std::vector<uint8_t>& body);
    void pass_on_looks(double now);
    void broadcast_reliable(MsgType type, const std::vector<uint8_t>& body, uint8_t except);
    void send_register(double now);
    RemotePlayer* player(uint8_t id);
    void event(NetEvent::Kind k, uint8_t player, const std::string& name, const std::string& text);

    DatagramTransport& t_;
    SessionSettings session_;
    NetIdentity me_;
    NetRandom rng_;
    ConnectionConfig cfg_;
    uint32_t session_id_;
    std::vector<std::unique_ptr<Client>> clients_;
    std::vector<RemotePlayer> players_;
    std::vector<Reserved> reserved_;
    PacketLoss loss_of_left_;
    LeaveReason last_leave_ = LeaveReason::Quit;
    std::vector<NetEvent> events_;
    std::vector<AppMessage> app_;
    double now_ = 0;
    HeroNetState local_;
    bool have_local_ = false;
    HeroLook look_;
    bool look_dirty_ = false;
    double last_states_ = -1e9, last_looks_ = -1e9;
    double start_ = -1;
    // Master
    NetAddress master_;
    uint64_t master_key_ = 0;
    uint32_t listing_id_ = 0;
    double next_register_ = 0;
    double refresh_ = 10;
    int registered_players_ = -1;
    NetAddress seen_;
};

class NetClient {
public:
    enum class State : uint8_t { Connecting, Connected, Reconnecting, Refused, Failed, Closed };

    NetClient(DatagramTransport& t, const NetAddress& host, const NetIdentity& me, uint32_t seed,
              const ConnectionConfig& cfg = ConnectionConfig());

    // Beitritt über den Master vermitteln lassen (Lochstanzen): schickt Join, solange verbunden wird.
    void set_introduction(const NetAddress& master, uint32_t listing_id);
    void update(double now);
    void set_local_state(const HeroNetState& s) {
        local_ = s;
        have_local_ = true;
    }
    // What the own hero wears; goes out when it changes.
    void set_local_look(const HeroLook& look);
    void send_chat(const std::string& text);
    void send_app(const std::vector<uint8_t>& body, bool reliable);
    std::vector<AppMessage> take_app() { return std::exchange(app_, {}); }
    void disconnect(double now);

    State state() const { return state_; }
    const char* state_text() const;
    bool connected() const { return state_ == State::Connected; }
    const SessionSettings& session() const { return session_; }
    uint8_t local_id() const { return id_; }
    const NetAddress& host() const { return host_; }
    const std::vector<RemotePlayer>& players() const { return players_; }
    std::vector<NetEvent> take_events();
    const std::string& failure() const { return failure_; }
    double rtt() const { return conn_.rtt(); }
    const ConnectionStats& stats() const { return conn_.stats(); }

    double connect_timeout = 10.0;   // Sekunden bis "Host nicht erreichbar"
    double reconnect_window = 30.0;  // so lange nach einer Zeitüberschreitung wiederverbinden
    double hello_interval = 0.25;
    double send_interval = 0.05;

private:
    void handle_delivered(const Delivered& msg, double now);
    void take_states(PacketReader& r, double now);
    void send_look(double now);
    void send_hello(double now);
    void fail(const std::string& why);
    RemotePlayer* player(uint8_t id);
    void event(NetEvent::Kind k, uint8_t player, const std::string& name, const std::string& text);

    DatagramTransport& t_;
    NetAddress host_;
    NetIdentity me_;
    NetRandom rng_;
    ConnectionConfig cfg_;
    Connection conn_;
    State state_ = State::Connecting;
    uint32_t nonce_ = 0;
    uint32_t token_ = 0;
    uint8_t id_ = 0;
    SessionSettings session_;
    std::vector<RemotePlayer> players_;
    std::vector<NetEvent> events_;
    std::vector<AppMessage> app_;
    double now_ = 0;
    HeroNetState local_;
    bool have_local_ = false;
    HeroLook look_, sent_look_;
    double phase_start_ = -1;  // Beginn des Verbindens bzw. Wiederverbindens
    double last_hello_ = -1e9, last_join_ = -1e9, last_states_ = -1e9, last_look_ = -1e9;
    double start_ = -1;
    NetAddress master_;
    uint32_t listing_id_ = 0;
    std::string failure_;
};

}  // namespace sacred::net
