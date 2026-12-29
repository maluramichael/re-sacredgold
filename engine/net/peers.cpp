#include "net/peers.h"

#include <algorithm>
#include <cmath>

namespace sacred::net {
namespace {

uint32_t ms_since(double now, double start) {
    const double d = now - start;
    return uint32_t(int64_t(std::floor((d < 0 ? 0 : d) * 1000.0)) & 0xffffffff);
}

// Chat je Spieler begrenzen: 1 Zeile je Sekunde, 5 auf einmal.
struct ChatBucket {
    double tokens = 5, last = 0;
    bool take(double now) {
        tokens = (std::min)(5.0, tokens + (now - last));
        last = now;
        if (tokens < 1) return false;
        tokens -= 1;
        return true;
    }
};

constexpr double kReserveSeconds = 60.0;  // Platz eines verlorenen Spielers bleibt so lange frei
constexpr double kLookInterval = 0.25;    // seconds between two messages about what a hero wears

}  // namespace

uint32_t NetRandom::next() {
    s_ ^= s_ << 13;
    s_ ^= s_ >> 17;
    s_ ^= s_ << 5;
    return s_;
}

uint32_t NetRandom::nonzero() {
    uint32_t v = 0;
    while (v == 0) v = next();
    return v;
}

// --- Host ---

struct NetHost::Client {
    NetAddress addr;
    uint8_t id = 0;
    uint32_t nonce = 0;
    uint32_t token = 0;
    uint32_t hero_class = 1;
    std::string name;
    Connection conn;
    ChatBucket chat;
    HeroNetState latest;
    bool has_latest = false;
    HeroLook look;
    bool look_dirty = false;  // not passed on yet
    explicit Client(uint32_t session, const ConnectionConfig& cfg) : conn(session, cfg) {}
};

NetHost::NetHost(DatagramTransport& t, const SessionSettings& session, const NetIdentity& me, uint32_t seed,
                 const ConnectionConfig& cfg)
    : t_(t), session_(session), me_(me), rng_(seed), cfg_(cfg) {
    if (session_.max_players < 1) session_.max_players = 1;
    if (session_.max_players > kMaxPlayersLimit) session_.max_players = kMaxPlayersLimit;
    session_.name = clean_text(session_.name, kMaxSessionNameBytes);
    if (session_.name.empty()) session_.name = "Sacred";
    me_.name = clean_text(me_.name, kMaxNameBytes);
    session_id_ = rng_.nonzero();
    master_key_ = (uint64_t(rng_.nonzero()) << 32) | rng_.nonzero();
}

NetHost::~NetHost() = default;

void NetHost::event(NetEvent::Kind k, uint8_t p, const std::string& name, const std::string& text) {
    NetEvent e;
    e.kind = k;
    e.player = p;
    e.name = name;
    e.text = text;
    events_.push_back(std::move(e));
}

std::vector<NetEvent> NetHost::take_events() {
    std::vector<NetEvent> out;
    out.swap(events_);
    return out;
}

RemotePlayer* NetHost::player(uint8_t id) {
    for (RemotePlayer& p : players_)
        if (p.id == id) return &p;
    return nullptr;
}

void NetHost::set_master(const NetAddress& master) {
    master_ = master;
    listing_id_ = 0;
    next_register_ = 0;
    registered_players_ = -1;
}

void NetHost::send_raw(const NetAddress& to, MsgType type, uint32_t session, const std::vector<uint8_t>& body) {
    PacketHeader h;
    h.type = type;
    h.session = session;
    t_.send(to, build_packet(h, body));
}

void NetHost::broadcast_reliable(MsgType type, const std::vector<uint8_t>& body, uint8_t except) {
    for (auto& c : clients_)
        if (c->id != except) c->conn.send_reliable(type, body);
}

void NetHost::send_register(double now) {
    RegisterMsg m;
    m.key = master_key_;
    m.players = uint8_t(player_count());
    m.max_players = uint8_t(session_.max_players);
    m.campaign = session_.underworld ? 1 : 0;
    m.difficulty = uint8_t(session_.difficulty);
    m.world_class = uint8_t(session_.world_class);
    m.engine_version = me_.engine_version;
    m.mod_hash = me_.mod_hash;
    m.name = session_.name;
    t_.send(master_, encode_register(rng_.next(), m));
    registered_players_ = player_count();
    // Bis zur ersten Antwort alle 2 s, danach im Takt des Masters.
    next_register_ = now + (listing_id_ ? refresh_ : 2.0);
}

void NetHost::handle_master(const Datagram& d, double now) {
    if (!master_.valid() || d.addr != master_) return;  // nur vom eingestellten Master
    PacketReader r(d.data);
    MasterHeader h;
    if (!read_master_header(r, &h)) return;
    if (h.type == MasterMsg::Registered) {
        RegisteredMsg m;
        if (!decode_registered(r, &m)) return;
        const bool first = listing_id_ == 0;
        listing_id_ = m.id;
        refresh_ = m.refresh_seconds >= 2 && m.refresh_seconds <= 120 ? m.refresh_seconds : 10;
        seen_.ip = m.seen_ip;
        seen_.port = m.seen_port;
        next_register_ = now + refresh_;
        if (first)
            event(NetEvent::Kind::MasterRegistered, 0, "",
                  std::to_string(m.id) + " (gesehen als " + seen_.to_string() + ")");
    } else if (h.type == MasterMsg::Introduce) {
        uint32_t id = 0, ip = 0;
        uint16_t port = 0;
        if (!decode_address_msg(r, &id, &ip, &port) || ip == 0 || port == 0) return;
        // Lochstanzen: drei Punch-Pakete öffnen die NAT-Zuordnung zum Spieler, sein Hello kommt dann durch.
        NetAddress to;
        to.ip = ip;
        to.port = port;
        for (int k = 0; k < 3; ++k) send_raw(to, MsgType::Punch, 0, std::vector<uint8_t>());
    } else if (h.type == MasterMsg::Refused) {
        const uint8_t why = r.u8();
        if (r.ok()) event(NetEvent::Kind::MasterRefused, 0, "", master_refuse_text(MasterRefuse(why)));
        next_register_ = now + 30;  // nicht drängeln
    }
}

void NetHost::handle_hello(const NetAddress& from, const HelloMsg& m, double now) {
    RefuseMsg refuse;
    refuse.nonce = m.nonce;
    if (m.engine_version != me_.engine_version)
        refuse.reason = RefuseReason::Version;
    else if (m.mod_hash != me_.mod_hash)
        refuse.reason = RefuseReason::Mods;
    else
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): 0 heißt kein Grund und kommt so aus dem Paket
        refuse.reason = RefuseReason(0);
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): 0 heißt kein Grund und kommt so aus dem Paket
    if (refuse.reason != RefuseReason(0)) {
        send_raw(from, MsgType::Refuse, 0, encode_refuse(refuse));
        return;
    }
    // Schon verbunden: gleiche Nonce heißt, Welcome ging verloren; neue Nonce, der Spieler hat neu begonnen.
    for (size_t i = 0; i < clients_.size(); ++i) {
        Client& c = *clients_[i];
        if (c.addr != from) continue;
        if (c.nonce == m.nonce) {
            WelcomeMsg w;
            w.nonce = c.nonce;
            w.player_id = c.id;
            w.rejoin_token = c.token;
            w.session = session_;
            send_raw(from, MsgType::Welcome, session_id_, encode_welcome(w));
            return;
        }
        drop_client(i, LeaveReason::Timeout, now);
        break;
    }
    // Wiederverbinden mit Schlüssel: dieselbe Nummer.
    int id = -1;
    uint32_t token = 0;
    for (size_t i = 0; i < reserved_.size(); ++i)
        if (m.rejoin_token != 0 && reserved_[i].token == m.rejoin_token) {
            id = reserved_[i].id;
            token = reserved_[i].token;
            reserved_.erase(reserved_.begin() + std::ptrdiff_t(i));
            break;
        }
    // Auch ein Spieler, dessen Verbindung beim Host noch nicht abgelaufen ist (neue Adresse nach NAT-Wechsel).
    if (id < 0 && m.rejoin_token != 0)
        for (size_t i = 0; i < clients_.size(); ++i)
            if (clients_[i]->token == m.rejoin_token) {
                id = clients_[i]->id;
                token = clients_[i]->token;
                drop_client(i, LeaveReason::Timeout, now);
                for (size_t k = 0; k < reserved_.size(); ++k)
                    if (reserved_[k].token == token) {
                        reserved_.erase(reserved_.begin() + std::ptrdiff_t(k));
                        break;
                    }
                break;
            }
    if (player_count() >= session_.max_players) {
        refuse.reason = RefuseReason::Full;
        send_raw(from, MsgType::Refuse, 0, encode_refuse(refuse));
        return;
    }
    if (id < 0) {
        // Kleinste freie Nummer, freigehaltene Plätze nur, wenn sonst keiner frei ist.
        for (int pass = 0; pass < 2 && id < 0; ++pass)
            for (int k = 1; k < kMaxPlayersLimit && id < 0; ++k) {
                bool used = false;
                for (auto& c : clients_) used = used || c->id == k;
                if (pass == 0)
                    for (const Reserved& r : reserved_) used = used || r.id == k;
                if (!used) id = k;
            }
        if (id < 0) {
            refuse.reason = RefuseReason::Full;
            send_raw(from, MsgType::Refuse, 0, encode_refuse(refuse));
            return;
        }
        for (size_t k = 0; k < reserved_.size(); ++k)
            if (reserved_[k].id == id) {
                reserved_.erase(reserved_.begin() + std::ptrdiff_t(k));
                break;
            }
        token = rng_.nonzero();
    }
    auto c = std::make_unique<Client>(session_id_, cfg_);
    c->addr = from;
    c->id = uint8_t(id);
    c->nonce = m.nonce;
    c->token = token;
    c->hero_class = m.hero_class;
    c->name = m.name.empty() ? "Spieler " + std::to_string(id) : m.name;
    c->conn.touch(now);
    WelcomeMsg w;
    w.nonce = m.nonce;
    w.player_id = c->id;
    w.rejoin_token = token;
    w.session = session_;
    send_raw(from, MsgType::Welcome, session_id_, encode_welcome(w));
    // Dem Neuen alle Anwesenden (Host zuerst), allen anderen den Neuen.
    PlayerInfoMsg host_info;
    host_info.id = 0;
    host_info.hero_class = uint8_t(me_.hero_class);
    host_info.name = me_.name;
    c->conn.send_reliable(MsgType::PlayerJoined, encode_player_info(host_info));
    c->conn.send_reliable(MsgType::HeroLook, encode_hero_look({0, look_}));
    for (auto& o : clients_) {
        PlayerInfoMsg pi;
        pi.id = o->id;
        pi.hero_class = uint8_t(o->hero_class);
        pi.name = o->name;
        c->conn.send_reliable(MsgType::PlayerJoined, encode_player_info(pi));
        c->conn.send_reliable(MsgType::HeroLook, encode_hero_look({o->id, o->look}));
    }
    PlayerInfoMsg me;
    me.id = c->id;
    me.hero_class = uint8_t(c->hero_class);
    me.name = c->name;
    broadcast_reliable(MsgType::PlayerJoined, encode_player_info(me), c->id);
    RemotePlayer rp;
    rp.id = c->id;
    rp.hero_class = c->hero_class;
    rp.name = c->name;
    players_.push_back(std::move(rp));
    event(NetEvent::Kind::Joined, c->id, c->name, from.to_string());
    clients_.push_back(std::move(c));
}

ConnectionStats NetHost::stats() const {
    ConnectionStats sum;
    for (const auto& c : clients_) {
        const ConnectionStats& s = c->conn.stats();
        sum.sent += s.sent;
        sum.resent += s.resent;
        sum.received += s.received;
    }
    return sum;
}

PacketLoss NetHost::packet_loss() const {
    PacketLoss sum = loss_of_left_;
    for (const auto& c : clients_) sum.add(c->conn.stats());
    return sum;
}

void NetHost::drop_client(size_t index, LeaveReason why, double now) {
    const uint8_t id = clients_[index]->id;
    const std::string name = clients_[index]->name;
    if (why == LeaveReason::Timeout) {
        Reserved r;
        r.id = id;
        r.token = clients_[index]->token;
        r.until = now + kReserveSeconds;
        reserved_.push_back(r);
    }
    loss_of_left_.add(clients_[index]->conn.stats());
    last_leave_ = why;
    clients_.erase(clients_.begin() + std::ptrdiff_t(index));
    players_.erase(std::remove_if(players_.begin(), players_.end(), [&](const RemotePlayer& p) { return p.id == id; }),
                   players_.end());
    PacketWriter w;
    w.u8(id);
    w.u8(uint8_t(why));
    broadcast_reliable(MsgType::PlayerLeft, w.data(), 0xff);
    event(NetEvent::Kind::Left, id, name, leave_reason_text(why));
}

void NetHost::handle_delivered(Client& c, const Delivered& msg, double now) {
    PacketReader r(msg.body);
    switch (msg.type) {
        case MsgType::OwnState: {
            uint32_t t = 0;
            HeroNetState s;
            if (!decode_own_state(r, &t, &s) || !hero_state_sane(s)) return;
            c.latest = s;
            c.has_latest = true;
            if (RemotePlayer* p = player(c.id)) {
                p->states.push(t, s, now);
                p->has_state = true;
            }
            return;
        }
        case MsgType::Chat: {
            ChatMsg m;
            if (!decode_chat(r, &m) || !c.chat.take(now)) return;
            m.from = c.id;
            broadcast_reliable(MsgType::Chat, encode_chat(m), c.id);
            event(NetEvent::Kind::Chat, c.id, c.name, m.text);
            return;
        }
        case MsgType::HeroLook: {
            HeroLookMsg m;
            if (!decode_hero_look(r, &m) || m.look == c.look) return;
            c.look = m.look;
            c.look_dirty = true;
            if (RemotePlayer* p = player(c.id)) p->look = m.look;
            return;
        }
        case MsgType::App:
            app_.push_back(AppMessage{c.id, msg.body});
            return;
        default:
            return;
    }
}

void NetHost::handle_game(const Datagram& d, double now) {
    PacketReader r(d.data);
    PacketHeader h;
    if (!read_header(r, &h)) return;
    if (h.type == MsgType::Hello) {
        HelloMsg m;
        if (decode_hello(r, &m)) handle_hello(d.addr, m, now);
        return;
    }
    if (h.type == MsgType::Punch) return;
    Client* c = nullptr;
    for (auto& o : clients_)
        if (o->addr == d.addr) c = o.get();
    if (!c) {
        // Ping ohne Sitzung (Spielsuche misst die Laufzeit): gleich große Antwort, keine Verstärkung.
        if (h.type == MsgType::Ping && h.session == 0) {
            const uint32_t t = r.u32();
            if (r.ok()) {
                PacketWriter w;
                w.u32(t);
                send_raw(d.addr, MsgType::Pong, 0, w.data());
            }
        }
        return;
    }
    if (h.session != session_id_) return;
    if (h.type == MsgType::Disconnect) {
        for (size_t i = 0; i < clients_.size(); ++i)
            if (clients_[i].get() == c) {
                drop_client(i, LeaveReason::Quit, now);
                break;
            }
        return;
    }
    std::vector<Delivered> got;
    c->conn.receive(h, r.cursor(), r.remaining(), now, &got);
    if (RemotePlayer* p = player(c->id)) p->rtt = c->conn.rtt();
    for (const Delivered& msg : got) handle_delivered(*c, msg, now);
}

void NetHost::update(double now) {
    if (start_ < 0) start_ = now;
    now_ = now;
    Datagram d;
    int budget = 512;
    while (budget-- > 0 && t_.receive(&d)) {
        if (d.data.size() > kMaxDatagram) continue;
        if (is_master_packet(d.data.data(), d.data.size()))
            handle_master(d, now);
        else if (is_game_packet(d.data.data(), d.data.size()))
            handle_game(d, now);
    }
    // Zeitüberschreitung
    for (size_t i = clients_.size(); i-- > 0;)
        if (clients_[i]->conn.timed_out(now)) drop_client(i, LeaveReason::Timeout, now);
    reserved_.erase(
        std::remove_if(reserved_.begin(), reserved_.end(), [&](const Reserved& r) { return now > r.until; }),
        reserved_.end());
    // Lagen an alle: jeder bekommt alle anderen (Host und Spieler), nicht sich selbst.
    std::vector<std::vector<uint8_t>> out;
    if (now - last_states_ >= send_interval) {
        last_states_ = now;
        std::vector<PlayerStateEntry> all;
        if (have_local_) all.push_back(PlayerStateEntry{0, local_});
        for (auto& c : clients_)
            if (c->has_latest) all.push_back(PlayerStateEntry{c->id, c->latest});
        const uint32_t t = ms_since(now, start_);
        for (auto& c : clients_) {
            std::vector<PlayerStateEntry> list;
            for (const PlayerStateEntry& e : all)
                if (e.id != c->id) list.push_back(e);
            if (list.empty()) continue;
            out.clear();
            c->conn.send_unreliable(MsgType::PlayerStates, encode_player_states(t, list), now, &out);
            for (const auto& p : out) t_.send(c->addr, p);
        }
    }
    pass_on_looks(now);
    for (auto& c : clients_) {
        out.clear();
        c->conn.poll(now, &out);
        for (const auto& p : out) t_.send(c->addr, p);
    }
    if (master_.valid() && (now >= next_register_ || registered_players_ != player_count())) send_register(now);
}

void NetHost::set_local_look(const HeroLook& look) {
    if (look == look_) return;
    look_ = look;
    look_dirty_ = true;
}

// Several changes within one interval go out as one message, whatever a player sends.
void NetHost::pass_on_looks(double now) {
    if (now - last_looks_ < kLookInterval) return;
    last_looks_ = now;
    if (look_dirty_) broadcast_reliable(MsgType::HeroLook, encode_hero_look({0, look_}), 0xff);
    look_dirty_ = false;
    for (auto& c : clients_) {
        if (c->look_dirty) broadcast_reliable(MsgType::HeroLook, encode_hero_look({c->id, c->look}), c->id);
        c->look_dirty = false;
    }
}

void NetHost::send_chat(const std::string& text) {
    ChatMsg m;
    m.from = 0;
    m.text = clean_text(text, kMaxChatBytes);
    if (m.text.empty()) return;
    broadcast_reliable(MsgType::Chat, encode_chat(m), 0xff);
    event(NetEvent::Kind::Chat, 0, me_.name, m.text);
}

void NetHost::send_app(uint8_t player, const std::vector<uint8_t>& body, bool reliable) {
    for (auto& c : clients_) {
        if (c->id != player) continue;
        if (reliable) {
            c->conn.send_reliable(MsgType::App, body);
            return;
        }
        std::vector<std::vector<uint8_t>> out;
        c->conn.send_unreliable(MsgType::App, body, now_, &out);
        for (const auto& p : out) t_.send(c->addr, p);
    }
}

size_t NetHost::pending(uint8_t player) const {
    for (const auto& c : clients_)
        if (c->id == player) return c->conn.pending();
    return 0;
}

void NetHost::close(double now) {
    PacketWriter w;
    w.u8(uint8_t(LeaveReason::HostClosed));
    for (auto& c : clients_)
        for (int k = 0; k < 3; ++k) send_raw(c->addr, MsgType::Disconnect, session_id_, w.data());
    clients_.clear();
    players_.clear();
    if (master_.valid()) t_.send(master_, encode_unregister(rng_.next(), master_key_));
    listing_id_ = 0;
    master_ = NetAddress();
    (void)now;
}

// --- Spieler ---

NetClient::NetClient(DatagramTransport& t, const NetAddress& host, const NetIdentity& me, uint32_t seed,
                     const ConnectionConfig& cfg)
    : t_(t), host_(host), me_(me), rng_(seed), cfg_(cfg), conn_(0, cfg) {
    me_.name = clean_text(me_.name, kMaxNameBytes);
    nonce_ = rng_.nonzero();
}

const char* NetClient::state_text() const {
    switch (state_) {
        case State::Connecting:
            return "verbinde";
        case State::Connected:
            return "verbunden";
        case State::Reconnecting:
            return "verbinde neu";
        case State::Refused:
            return "abgewiesen";
        case State::Failed:
            return "fehlgeschlagen";
        case State::Closed:
            return "getrennt";
    }
    return "?";
}

void NetClient::event(NetEvent::Kind k, uint8_t p, const std::string& name, const std::string& text) {
    NetEvent e;
    e.kind = k;
    e.player = p;
    e.name = name;
    e.text = text;
    events_.push_back(std::move(e));
}

std::vector<NetEvent> NetClient::take_events() {
    std::vector<NetEvent> out;
    out.swap(events_);
    return out;
}

RemotePlayer* NetClient::player(uint8_t id) {
    for (RemotePlayer& p : players_)
        if (p.id == id) return &p;
    return nullptr;
}

void NetClient::set_introduction(const NetAddress& master, uint32_t listing_id) {
    master_ = master;
    listing_id_ = listing_id;
}

void NetClient::fail(const std::string& why) {
    state_ = State::Failed;
    failure_ = why;
    players_.clear();
    event(NetEvent::Kind::Failed, 0, "", why);
}

void NetClient::send_hello(double now) {
    HelloMsg m;
    m.nonce = nonce_;
    m.engine_version = me_.engine_version;
    m.mod_hash = me_.mod_hash;
    m.rejoin_token = token_;
    m.hero_class = uint8_t(me_.hero_class);
    m.name = me_.name;
    PacketHeader h;
    h.type = MsgType::Hello;
    t_.send(host_, build_packet(h, encode_hello(m)));
    last_hello_ = now;
    if (master_.valid() && listing_id_ && now - last_join_ >= 1.0) {
        t_.send(master_, encode_join(rng_.next(), listing_id_));
        last_join_ = now;
    }
}

void NetClient::take_states(PacketReader& r, double now) {
    uint32_t t = 0;
    std::vector<PlayerStateEntry> list;
    if (!decode_player_states(r, &t, &list)) return;
    for (const PlayerStateEntry& e : list) {
        if (e.id == id_ || !hero_state_sane(e.state)) continue;
        if (RemotePlayer* p = player(e.id)) {
            p->states.push(t, e.state, now);
            p->has_state = true;
        }
    }
}

void NetClient::handle_delivered(const Delivered& msg, double now) {
    PacketReader r(msg.body);
    switch (msg.type) {
        case MsgType::PlayerJoined: {
            PlayerInfoMsg m;
            if (!decode_player_info(r, &m) || m.id == id_) return;
            RemotePlayer* p = player(m.id);
            if (!p) {
                players_.push_back(RemotePlayer());
                p = &players_.back();
            }
            p->id = m.id;
            p->hero_class = m.hero_class;
            p->name = m.name;
            event(NetEvent::Kind::Joined, m.id, m.name, "");
            return;
        }
        case MsgType::PlayerLeft: {
            const uint8_t id = r.u8();
            const uint8_t why = r.u8();
            if (!r.ok()) return;
            std::string name;
            if (RemotePlayer* p = player(id)) name = p->name;
            players_.erase(
                std::remove_if(players_.begin(), players_.end(), [&](const RemotePlayer& p) { return p.id == id; }),
                players_.end());
            event(NetEvent::Kind::Left, id, name, leave_reason_text(LeaveReason(why)));
            return;
        }
        case MsgType::PlayerStates:
            take_states(r, now);
            return;
        case MsgType::Chat: {
            ChatMsg m;
            if (!decode_chat(r, &m)) return;
            std::string name;
            if (RemotePlayer* p = player(m.from)) name = p->name;
            event(NetEvent::Kind::Chat, m.from, name, m.text);
            return;
        }
        case MsgType::HeroLook: {
            HeroLookMsg m;
            if (!decode_hero_look(r, &m)) return;
            if (RemotePlayer* p = player(m.id)) p->look = m.look;
            return;
        }
        case MsgType::App:
            app_.push_back(AppMessage{0, msg.body});
            return;
        default:
            return;
    }
}

void NetClient::update(double now) {
    if (start_ < 0) start_ = now;
    now_ = now;
    if (phase_start_ < 0) phase_start_ = now;
    Datagram d;
    int budget = 512;
    while (budget-- > 0 && t_.receive(&d)) {
        if (d.addr != host_ || !is_game_packet(d.data.data(), d.data.size())) continue;
        PacketReader r(d.data);
        PacketHeader h;
        if (!read_header(r, &h)) continue;
        if (h.type == MsgType::Welcome && (state_ == State::Connecting || state_ == State::Reconnecting)) {
            WelcomeMsg w;
            if (!decode_welcome(r, &w) || w.nonce != nonce_) continue;
            const bool again = state_ == State::Reconnecting;
            id_ = w.player_id;
            token_ = w.rejoin_token;
            session_ = w.session;
            conn_ = Connection(h.session, cfg_);
            conn_.touch(now);
            sent_look_ = HeroLook();  // the host starts with an empty one
            players_.clear();         // der Host schickt alle Anwesenden neu
            state_ = State::Connected;
            event(again ? NetEvent::Kind::Reconnected : NetEvent::Kind::Connected, id_, me_.name, session_.name);
            continue;
        }
        if (h.type == MsgType::Refuse && (state_ == State::Connecting || state_ == State::Reconnecting)) {
            RefuseMsg m;
            if (!decode_refuse(r, &m) || m.nonce != nonce_) continue;
            state_ = State::Refused;
            failure_ = refuse_reason_text(m.reason);
            event(NetEvent::Kind::Refused, 0, "", failure_);
            continue;
        }
        if (state_ != State::Connected || h.session != conn_.session()) continue;
        if (h.type == MsgType::Disconnect) {
            const uint8_t why = r.u8();
            // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): 0 = keiner
            fail(std::string("Host: ") + leave_reason_text(LeaveReason(r.ok() ? why : 0)));
            state_ = State::Closed;
            return;
        }
        std::vector<Delivered> got;
        conn_.receive(h, r.cursor(), r.remaining(), now, &got);
        for (const Delivered& msg : got) handle_delivered(msg, now);
    }
    std::vector<std::vector<uint8_t>> out;
    switch (state_) {
        case State::Connecting:
        case State::Reconnecting: {
            const double limit = state_ == State::Connecting ? connect_timeout : reconnect_window;
            if (now - phase_start_ > limit) {
                fail(state_ == State::Connecting ? "Host " + host_.to_string() + " antwortet nicht"
                                                 : "Verbindung zum Host verloren");
                return;
            }
            if (now - last_hello_ >= hello_interval) send_hello(now);
            return;
        }
        case State::Connected:
            if (conn_.timed_out(now)) {
                state_ = State::Reconnecting;
                phase_start_ = now;
                nonce_ = rng_.nonzero();
                event(NetEvent::Kind::ConnectionLost, 0, "", "Zeitüberschreitung, verbinde neu");
                send_hello(now);
                return;
            }
            if (have_local_ && now - last_states_ >= send_interval) {
                last_states_ = now;
                conn_.send_unreliable(MsgType::OwnState, encode_own_state(ms_since(now, start_), local_), now, &out);
            }
            send_look(now);
            conn_.poll(now, &out);
            for (const auto& p : out) t_.send(host_, p);
            return;
        default:
            return;
    }
}

void NetClient::set_local_look(const HeroLook& look) {
    look_ = look;
}

void NetClient::send_look(double now) {
    if (look_ == sent_look_ || now - last_look_ < kLookInterval) return;
    last_look_ = now;
    sent_look_ = look_;
    conn_.send_reliable(MsgType::HeroLook, encode_hero_look({id_, look_}));
}

void NetClient::send_chat(const std::string& text) {
    if (state_ != State::Connected) return;
    ChatMsg m;
    m.from = id_;
    m.text = clean_text(text, kMaxChatBytes);
    if (m.text.empty()) return;
    conn_.send_reliable(MsgType::Chat, encode_chat(m));
    event(NetEvent::Kind::Chat, id_, me_.name, m.text);  // eigene Zeile sofort zeigen
}

void NetClient::send_app(const std::vector<uint8_t>& body, bool reliable) {
    if (state_ != State::Connected) return;
    if (reliable) {
        conn_.send_reliable(MsgType::App, body);
        return;
    }
    std::vector<std::vector<uint8_t>> out;
    conn_.send_unreliable(MsgType::App, body, now_, &out);
    for (const auto& p : out) t_.send(host_, p);
}

void NetClient::disconnect(double now) {
    if (state_ == State::Connected) {
        PacketHeader h;
        h.type = MsgType::Disconnect;
        h.session = conn_.session();
        PacketWriter w;
        w.u8(uint8_t(LeaveReason::Quit));
        for (int k = 0; k < 3; ++k) t_.send(host_, build_packet(h, w.data()));
    }
    state_ = State::Closed;
    players_.clear();
    (void)now;
}

}  // namespace sacred::net
