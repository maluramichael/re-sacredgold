// Paket net (Mehrspieler, Meilenstein 17, docs/module-net.md): Paketformat, Zuverlässigkeit über eine
// verlustbehaftete Verbindung im Speicher, Glättung, Master-Server-Logik ohne Netz, Host und Spieler im Speicher
// und ein echter Lauf über 127.0.0.1 (Master, Host und Spieler im selben Prozess). Braucht keine Spieldaten.
#include <windows.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "net/browser.h"
#include "net/connection.h"
#include "net/interpolation.h"
#include "net/master.h"
#include "net/peers.h"
#include "net/protocol.h"
#include "net/udp_socket.h"
#include "net/wire.h"
#include "re/lobby_server.h"

using namespace sacred::net;
using sacred::test::check;

namespace {

// Verbindung im Speicher mit Verlust, Verdopplung, Laufzeit und Schwankung (vertauscht die Reihenfolge).
struct MemNet {
    struct Packet {
        double at;
        NetAddress from, to;
        std::vector<uint8_t> data;
    };
    double now = 0;
    double loss = 0, duplicate = 0;
    double delay = 0.02, jitter = 0.03;
    bool cut = false;
    uint32_t rng = 12345;
    std::vector<Packet> flight;
    std::map<NetAddress, std::deque<Datagram>> inbox;
    uint64_t sent = 0, lost = 0;

    double rnd() {
        rng = rng * 1103515245u + 12345u;
        return double((rng >> 8) & 0xffff) / 65536.0;
    }
    void send(const NetAddress& from, const NetAddress& to, const uint8_t* d, size_t n) {
        ++sent;
        if (cut || rnd() < loss) {
            ++lost;
            return;
        }
        const int copies = rnd() < duplicate ? 2 : 1;
        for (int k = 0; k < copies; ++k)
            flight.push_back(Packet{now + delay + rnd() * jitter, from, to, std::vector<uint8_t>(d, d + n)});
    }
    void advance(double t) {
        now = t;
        for (size_t i = 0; i < flight.size();) {
            if (flight[i].at <= now) {
                Datagram g;
                g.addr = flight[i].from;
                g.data = std::move(flight[i].data);
                inbox[flight[i].to].push_back(std::move(g));
                flight.erase(flight.begin() + std::ptrdiff_t(i));
            } else {
                ++i;
            }
        }
    }
};

class MemEndpoint : public DatagramTransport {
public:
    MemEndpoint(MemNet& net, const NetAddress& a) : net_(net), addr_(a) {}
    bool send(const NetAddress& to, const uint8_t* d, size_t n) override {
        net_.send(addr_, to, d, n);
        return true;
    }
    bool receive(Datagram* out) override {
        std::deque<Datagram>& q = net_.inbox[addr_];
        if (q.empty()) return false;
        *out = std::move(q.front());
        q.pop_front();
        return true;
    }
    NetAddress local_address() const override { return addr_; }

private:
    MemNet& net_;
    NetAddress addr_;
};

std::vector<uint8_t> number_body(uint32_t v) {
    PacketWriter w;
    w.u32(v);
    w.pad_to(40);
    return w.data();
}

double wall_seconds() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

}  // namespace

SACRED_TEST(net_wire) {
    PacketWriter w;
    w.u8(0xab);
    w.u16(0x1234);
    w.u32(0xdeadbeef);
    w.u64(0x0102030405060708ull);
    w.f32(-1.5f);
    w.str("Grüße", 32);
    w.str("abcdef", 3);
    PacketReader r(w.data());
    const bool vals = r.u8() == 0xab && r.u16() == 0x1234 && r.u32() == 0xdeadbeef &&
                      r.u64() == 0x0102030405060708ull && r.f32() == -1.5f;
    const std::string s1 = r.str(32), s2 = r.str(32);
    check(vals && s1 == "Grüße" && s2 == "abc" && r.ok() && r.remaining() == 0, "Schreiben und Lesen, Text gekürzt");
    check(w.data()[1] == 0x34 && w.data()[2] == 0x12, "little-endian");
    r.u8();
    check(!r.ok(), "Lesen hinter dem Ende setzt ok() auf false");
    // UTF-8 nicht mitten im Zeichen kürzen ("ü" = 2 Byte).
    check(utf8_truncate("aü", 2) == "a" && utf8_truncate("aü", 3) == "aü", "UTF-8 an Zeichengrenze gekürzt");
    check(clean_text("  Hal\x01lo\x7f  ", 24) == "Hallo" && clean_text("a\xff"
                                                                       "b",
                                                                       24) == "a?b",
          "Text gesäubert: Steuerzeichen weg, kaputtes UTF-8 als ?");
    // Zu langer Text beim Lesen ist ein Fehler.
    PacketWriter w2;
    w2.str(std::string(40, 'x'), 255);
    PacketReader r2(w2.data());
    r2.str(24);
    check(!r2.ok(), "zu langer Text beim Lesen abgewiesen");

    NetAddress a;
    std::string err;
    check(parse_address("127.0.0.1:26180", 1, &a, &err) && a.ip == 0x7f000001u && a.port == 26180, "Adresse mit Port");
    check(parse_address(" 203.0.113.3 ", 26180, &a, &err) && a.port == 26180 && a.to_string() == "203.0.113.3:26180",
          "Adresse ohne Port nimmt die Vorgabe");
    uint32_t ip = 0;
    check(!parse_ipv4("1.2.3", &ip) && !parse_ipv4("1.2.3.256", &ip) && !parse_ipv4("1.2.3.4.5", &ip) &&
              !parse_ipv4("01234.1.1.1", &ip),
          "kaputte IPv4-Adressen abgewiesen");
    const bool bad = !parse_address("1.2.3.4:0", 1, &a, &err) && !parse_address("1.2.3.4:70000", 1, &a, &err) &&
                     !parse_address("1.2.3.4:x", 1, &a, &err) && !parse_address("", 1, &a, &err) &&
                     !parse_address("bad host!:1", 1, &a, &err);
    check(bad, "kaputte Ports und Namen abgewiesen (" + err + ")");
    check(mod_list_hash({}) == 0 && mod_list_hash({"A", "b"}) == mod_list_hash({"a", "B"}) &&
              mod_list_hash({"a", "b"}) != mod_list_hash({"b", "a"}),
          "Prüfsumme der Mod-Liste: leer 0, Groß/klein egal, Reihenfolge zählt");
}

SACRED_TEST(net_protocol) {
    PacketHeader h;
    h.type = MsgType::Chat;
    h.flags = kFlagReliable;
    h.session = 0x11223344;
    h.seq = 65535;
    h.ack = 7;
    const std::vector<uint8_t> p = build_packet(h, {1, 2, 3});
    PacketReader r(p);
    PacketHeader g;
    check(p.size() == kHeaderSize + 3 && read_header(r, &g) && g.type == MsgType::Chat && g.reliable() &&
              g.session == 0x11223344 && g.seq == 65535 && g.ack == 7 && r.remaining() == 3,
          "Kopf: 16 Byte, alle Felder zurück");
    std::vector<uint8_t> bad = p;
    bad[4] = 99;  // andere Version
    PacketReader rb(bad);
    check(!read_header(rb, &g), "andere Protokollversion abgewiesen");
    check(is_game_packet(p.data(), p.size()) && !is_master_packet(p.data(), p.size()), "Kennung RSGN");
    check(seq_diff(2, 65535) == 3 && seq_diff(65535, 2) == -3 && seq_diff(5, 5) == 0, "Nummern mit Überlauf");

    HelloMsg hello;
    hello.nonce = 42;
    hello.mod_hash = 7;
    hello.rejoin_token = 9;
    hello.hero_class = 8;
    hello.name = "Gast mit einem sehr langen Namen über 24 Byte";
    std::vector<uint8_t> hb = encode_hello(hello);
    PacketReader hr(hb);
    HelloMsg h2;
    check(decode_hello(hr, &h2) && h2.nonce == 42 && h2.mod_hash == 7 && h2.rejoin_token == 9 && h2.hero_class == 8 &&
              h2.name.size() <= kMaxNameBytes && h2.name.compare(0, 8, "Gast mit") == 0,
          "Hello hin und zurück, Name auf 24 Byte gekürzt");
    WelcomeMsg wm;
    wm.nonce = 42;
    wm.player_id = 3;
    wm.rejoin_token = 77;
    wm.session.name = "Test";
    wm.session.max_players = 4;
    wm.session.underworld = true;
    wm.session.difficulty = 1;
    wm.session.world_class = 2;
    std::vector<uint8_t> wb = encode_welcome(wm);
    PacketReader wr(wb);
    WelcomeMsg w2;
    check(decode_welcome(wr, &w2) && w2.player_id == 3 && w2.rejoin_token == 77 && w2.session.name == "Test" &&
              w2.session.underworld && w2.session.difficulty == 1 && w2.session.world_class == 2,
          "Welcome mit Sitzung hin und zurück");
    std::vector<PlayerStateEntry> list = {{0, {100.5f, 200.25f, 1, 2, 16384}}, {2, {5, 6, 0, 0, 0}}};
    std::vector<uint8_t> sb = encode_player_states(1234, list);
    PacketReader sr(sb);
    uint32_t t = 0;
    std::vector<PlayerStateEntry> l2;
    check(decode_player_states(sr, &t, &l2) && t == 1234 && l2.size() == 2 && l2[0].state.x == 100.5f &&
              l2[0].state.floor == 1 && l2[0].state.gait == 2 && l2[0].state.heading == 16384 && l2[1].id == 2,
          "Lagen aller Spieler hin und zurück");
    check(kHeaderSize + sb.size() < 64,
          "Lagen zweier Spieler in einem kleinen Paket (" + std::to_string(kHeaderSize + sb.size()) + " Byte)");
    HeroNetState nan_state;
    nan_state.x = std::nanf("");
    HeroNetState far_state;
    far_state.x = 1e9f;
    check(hero_state_sane(list[0].state) && !hero_state_sane(nan_state) && !hero_state_sane(far_state),
          "unsinnige Lagen erkannt (NaN, außerhalb der Welt)");
    double dx = 0, dy = 0;
    dir_from_heading(heading_from_dir(0, 1), &dx, &dy);
    check(std::fabs(dx) < 1e-3 && std::fabs(dy - 1) < 1e-3 && heading_from_dir(1, 0) == 0, "Richtung <-> Winkel");
    ChatMsg cm;
    cm.from = 1;
    cm.text = std::string(200, 'z');
    std::vector<uint8_t> cb = encode_chat(cm);
    PacketReader cr(cb);
    ChatMsg c2;
    check(decode_chat(cr, &c2) && c2.text.size() == kMaxChatBytes, "Chat auf 120 Byte gekürzt");

    // Master-Pakete
    RegisterMsg reg;
    reg.key = 0x1122334455667788ull;
    reg.players = 2;
    reg.max_players = 4;
    reg.campaign = 1;
    reg.difficulty = 1;
    reg.name = "Runde";
    std::vector<uint8_t> rg = encode_register(5, reg);
    PacketReader rr(rg);
    MasterHeader mh;
    RegisterMsg r2;
    check(read_master_header(rr, &mh) && mh.type == MasterMsg::Register && mh.nonce == 5 && decode_register(rr, &r2) &&
              r2.key == reg.key && r2.players == 2 && r2.campaign == 1 && r2.name == "Runde",
          "Register hin und zurück");
    check(encode_list(1, 0).size() == kListRequestBytes, "Liste-Anfrage auf 128 Byte aufgefüllt");
    ListingMsg lm;
    lm.pages = 1;
    lm.total = 8;
    for (int i = 0; i < kListPageSize; ++i) {
        ListingEntry e;
        e.id = uint32_t(i + 1);
        e.name = std::string(kMaxSessionNameBytes, 'n');
        lm.entries.push_back(e);
    }
    const std::vector<uint8_t> lb = encode_listing(1, lm);
    check(lb.size() <= 4 * kListRequestBytes && lb.size() <= kMaxDatagram,
          "volle Listenseite höchstens viermal so groß wie die Anfrage (" + std::to_string(lb.size()) + " Byte)");
}

SACRED_TEST(net_reliability) {
    // Zwei Verbindungen über 30 % Verlust, 5 % Verdopplung und Schwankung (Reihenfolge vertauscht).
    MemNet net;
    net.loss = 0.30;
    net.duplicate = 0.05;
    const NetAddress A = make_address(10, 0, 0, 1, 1000), B = make_address(10, 0, 0, 2, 2000);
    Connection ca(77), cb(77);
    const int N = 300;
    for (int i = 0; i < N; ++i) {
        ca.send_reliable(MsgType::Chat, number_body(uint32_t(i)));
        cb.send_reliable(MsgType::Chat, number_body(uint32_t(10000 + i)));
    }
    std::vector<uint32_t> got_b, got_a;
    int unrel_sent = 0, unrel_got = 0, unrel_backwards = 0;
    uint32_t last_unrel = 0;
    auto pump = [&](Connection& c, const NetAddress& me, std::vector<uint32_t>& got) {
        std::deque<Datagram>& q = net.inbox[me];
        while (!q.empty()) {
            Datagram d = std::move(q.front());
            q.pop_front();
            PacketReader r(d.data);
            PacketHeader h;
            if (!read_header(r, &h) || h.session != 77) continue;
            std::vector<Delivered> out;
            c.receive(h, r.cursor(), r.remaining(), net.now, &out);
            for (const Delivered& m : out) {
                PacketReader br(m.body);
                const uint32_t v = br.u32();
                if (m.reliable) {
                    got.push_back(v);
                } else if (m.type == MsgType::OwnState) {
                    ++unrel_got;
                    if (v < last_unrel) ++unrel_backwards;
                    last_unrel = v;
                }
            }
        }
    };
    double t = 0;
    for (int step = 0;
         step < 3000 && (got_b.size() < size_t(N) || got_a.size() < size_t(N) || ca.pending() || cb.pending());
         ++step) {
        t += 0.01;
        net.advance(t);
        pump(ca, A, got_a);
        pump(cb, B, got_b);
        std::vector<std::vector<uint8_t>> out;
        if (step % 5 == 0) {
            ca.send_unreliable(MsgType::OwnState, number_body(uint32_t(unrel_sent++)), t, &out);
        }
        ca.poll(t, &out);
        for (const auto& p : out) net.send(A, B, p.data(), p.size());
        out.clear();
        cb.poll(t, &out);
        for (const auto& p : out) net.send(B, A, p.data(), p.size());
    }
    bool order_b = got_b.size() == size_t(N), order_a = got_a.size() == size_t(N);
    for (int i = 0; order_b && i < N; ++i) order_b = got_b[size_t(i)] == uint32_t(i);
    for (int i = 0; order_a && i < N; ++i) order_a = got_a[size_t(i)] == uint32_t(10000 + i);
    std::printf(
        "     %zu und %zu von %d zuverlässigen Nachrichten in %.1f s, %llu Pakete, %llu verloren, "
        "%llu neu gesendet, %llu doppelt, %llu vorausgeeilt, Laufzeit %.0f ms\n",
        got_b.size(), got_a.size(), N, t, static_cast<unsigned long long>(net.sent),
        static_cast<unsigned long long>(net.lost), static_cast<unsigned long long>(ca.stats().resent),
        static_cast<unsigned long long>(cb.stats().duplicates),
        static_cast<unsigned long long>(cb.stats().out_of_order), ca.rtt() * 1000.0);
    check(order_b && order_a,
          "300 zuverlässige Nachrichten je Richtung genau einmal und in Reihenfolge trotz 30 % Verlust");
    check(ca.pending() == 0 && cb.pending() == 0, "Sendepuffer leer (alles bestätigt)");
    check(cb.stats().duplicates > 0 && cb.stats().out_of_order > 0 && ca.stats().resent > 0,
          "Verdopplung, Vertauschung und Neusenden kamen im Lauf wirklich vor");
    check(unrel_got > 0 && unrel_got < unrel_sent && unrel_backwards == 0,
          "unzuverlässige Lagen: Verlust erlaubt, nie rückwärts (" + std::to_string(unrel_got) + " von " +
              std::to_string(unrel_sent) + ")");
    check(ca.rtt() > 0.02 && ca.rtt() < 0.2, "Laufzeit gemessen (" + std::to_string(ca.rtt()) + " s)");
    // Getrennt: nach 10 s ohne Paket gilt die Verbindung als verloren.
    net.cut = true;
    const double cut_at = t;
    while (!ca.timed_out(t) && t < cut_at + 20) {
        t += 0.1;
        net.advance(t);
        pump(ca, A, got_a);
        std::vector<std::vector<uint8_t>> out;
        ca.poll(t, &out);
        for (const auto& p : out) net.send(A, B, p.data(), p.size());
    }
    check(ca.timed_out(t) && t - cut_at >= 9.5 && t - cut_at <= 11, "Zeitüberschreitung nach 10 s ohne Paket");
}

SACRED_TEST(net_interpolation) {
    StateBuffer b;
    // Ein Held läuft mit 300 Einheiten/s entlang x, Proben alle 50 ms, Laufzeit 40 bis 90 ms.
    uint32_t rng = 7;
    double max_err = 0;
    for (int i = 0; i <= 40; ++i) {
        HeroNetState s;
        s.x = float(1000 + 300.0 * i * 0.05);
        s.y = 500;
        s.gait = 2;
        rng = rng * 1103515245u + 12345u;
        const double lat = 0.04 + double((rng >> 16) % 50) / 1000.0;
        b.push(uint32_t(i * 50), s, i * 0.05 + lat);
    }
    // Abgefragt in 10-ms-Schritten: die Lage folgt der wahren Bahn (um die Verzögerung versetzt) ohne Sprünge.
    double prev = -1;
    bool monotonic = true;
    for (double now = 0.6; now < 2.0; now += 0.01) {
        HeroNetState o;
        double speed = 0;
        b.sample(now, &o, &speed);
        if (prev >= 0 && o.x < prev - 1e-3) monotonic = false;
        prev = o.x;
        if (now > 0.8 && now < 1.9) {
            // Wahre Lage zur Absenderzeit now - Versatz - Verzögerung, Versatz zwischen 40 und 90 ms.
            const double lo = 1000 + 300.0 * (now - 0.09 - b.delay), hi = 1000 + 300.0 * (now - 0.04 - b.delay);
            const double err = o.x < lo ? lo - o.x : (o.x > hi ? o.x - hi : 0);
            if (err > max_err) max_err = err;
        }
    }
    check(monotonic, "geglättete Lage läuft ohne Rücksprung trotz schwankender Laufzeit");
    check(max_err < 1.0, "geglättete Lage liegt auf der wahren Bahn (Abweichung " + std::to_string(max_err) + ")");
    // Teleport: großer Sprung zwischen zwei Proben wird nicht durchlaufen.
    StateBuffer t;
    HeroNetState a, z;
    a.x = 0;
    z.x = 5000;
    t.push(0, a, 0.0);
    t.push(50, z, 0.05);
    HeroNetState o;
    t.sample(0.05 + t.delay + 0.02, &o);  // hinter der Mitte
    check(o.x == 5000.0f, "Teleport springt statt zu gleiten");
    // Ältere Probe nach neuerer wird verworfen.
    t.push(10, a, 0.06);
    check(t.size() == 2, "verspätete ältere Probe verworfen");
}

SACRED_TEST(net_master_logic) {
    MasterConfig cfg;
    cfg.max_per_address = 2;
    cfg.max_sessions = 3;
    cfg.rate_per_second = 5;
    cfg.rate_burst = 10;
    cfg.expiry = 30;
    MasterRegistry m(cfg);
    const NetAddress h1 = make_address(203, 0, 113, 5, 26180), h2 = make_address(198, 51, 100, 7, 40000),
                     player = make_address(192, 0, 2, 9, 51000);
    std::vector<Datagram> out;
    double now = 100;
    auto reg = [&](const NetAddress& from, uint64_t key, const std::string& name, uint8_t players) {
        RegisterMsg r;
        r.key = key;
        r.players = players;
        r.max_players = 4;
        r.name = name;
        out.clear();
        const std::vector<uint8_t> p = encode_register(1, r);
        m.handle(from, p.data(), p.size(), now, &out);
    };
    reg(h1, 1001, "Erste", 1);
    MasterHeader mh;
    RegisteredMsg ra;
    bool ok = out.size() == 1 && out[0].addr == h1;
    if (ok) {
        PacketReader r(out[0].data);
        ok = read_master_header(r, &mh) && mh.type == MasterMsg::Registered && decode_registered(r, &ra) &&
             ra.seen_ip == h1.ip && ra.seen_port == h1.port && ra.refresh_seconds == 10;
    }
    check(ok && m.sessions().size() == 1, "Anmelden: Registered mit Kennung und gesehener Adresse");
    const uint32_t first_id = ra.id;
    now += 5;
    reg(h1, 1001, "Erste umbenannt", 3);
    check(m.sessions().size() == 1 && m.sessions()[0].info.players == 3 &&
              m.sessions()[0].info.name == "Erste umbenannt" && m.sessions()[0].id == first_id,
          "Lebenszeichen frischt auf (gleiche Kennung, neue Spielerzahl)");
    reg(h2, 1001, "Klau", 1);
    check(m.sessions()[0].info.name == "Erste umbenannt" && out.size() == 1,
          "fremde Adresse mit bekanntem Schlüssel abgewiesen");
    reg(h1, 1002, "Zweite", 1);
    reg(h1, 1003, "Dritte", 1);
    check(m.sessions().size() == 2, "höchstens 2 Sitzungen je Adresse");
    reg(h2, 2001, std::string("Na\x01me mit \x7f Steuerzeichen und viel zu langem Text"), 1);
    check(m.sessions().size() == 3 && m.sessions()[2].info.name.size() <= kMaxSessionNameBytes &&
              m.sessions()[2].info.name.find('\x01') == std::string::npos,
          "Name gesäubert und gekürzt");
    reg(h2, 2002, "Zu viel", 1);
    check(m.sessions().size() == 3, "höchstens 3 Sitzungen insgesamt");

    // Liste
    out.clear();
    std::vector<uint8_t> lp = encode_list(9, 0);
    m.handle(player, lp.data(), lp.size(), now, &out);
    ListingMsg lm;
    ok = out.size() == 1;
    if (ok) {
        PacketReader r(out[0].data);
        ok = read_master_header(r, &mh) && mh.nonce == 9 && decode_listing(r, &lm);
    }
    check(ok && lm.entries.size() == 3 && lm.pages == 1 && lm.entries[0].ip == h1.ip && lm.entries[0].players == 3,
          "Liste mit drei Sitzungen und Adressen der Hosts");
    out.clear();
    std::vector<uint8_t> small = lp;
    small.resize(40);
    m.handle(player, small.data(), small.size(), now, &out);
    check(out.empty(), "zu kleine Liste-Anfrage ohne Antwort (keine Verstärkung)");

    // Vermittlung
    out.clear();
    std::vector<uint8_t> jp = encode_join(3, first_id);
    m.handle(player, jp.data(), jp.size(), now, &out);
    ok = out.size() == 2 && out[0].addr == player && out[1].addr == h1;
    uint32_t id = 0, ip = 0;
    uint16_t port = 0;
    if (ok) {
        PacketReader r(out[1].data);
        ok = read_master_header(r, &mh) && mh.type == MasterMsg::Introduce && decode_address_msg(r, &id, &ip, &port) &&
             ip == player.ip && port == player.port;
    }
    check(ok, "Beitreten: Adresse des Hosts an den Spieler, Adresse des Spielers an den Host");

    // Abmelden nur von derselben Adresse.
    out.clear();
    std::vector<uint8_t> up = encode_unregister(1, 1002);
    m.handle(h2, up.data(), up.size(), now, &out);
    check(m.sessions().size() == 3, "Abmelden von fremder Adresse wirkt nicht");
    m.handle(h1, up.data(), up.size(), now, &out);
    check(m.sessions().size() == 2, "Abmelden mit Schlüssel von der eigenen Adresse");

    // Ablauf: Sitzung 1001 frischt auf, 2001 nicht.
    now += 20;
    reg(h1, 1001, "Erste umbenannt", 3);
    now += 15;
    m.expire(now);
    check(m.sessions().size() == 1 && m.sessions()[0].info.key == 1001,
          "Ablauf nach 30 s ohne Lebenszeichen, aufgefrischte bleibt");
    now += 31;
    m.expire(now);
    check(m.sessions().empty(), "letzte Sitzung abgelaufen");

    // Rate-Limit: 10 auf einmal, dann 5 je Sekunde.
    const NetAddress flood = make_address(192, 0, 2, 66, 1234);
    int answered = 0;
    for (int i = 0; i < 40; ++i) {
        out.clear();
        m.handle(flood, lp.data(), lp.size(), now, &out);
        answered += out.empty() ? 0 : 1;
    }
    check(answered == 10, "Rate-Limit: 10 von 40 Anfragen auf einmal beantwortet (" + std::to_string(answered) + ")");
    now += 1.0;
    answered = 0;
    for (int i = 0; i < 40; ++i) {
        out.clear();
        m.handle(flood, lp.data(), lp.size(), now, &out);
        answered += out.empty() ? 0 : 1;
    }
    check(answered == 5, "nach 1 s wieder 5 Anfragen (" + std::to_string(answered) + ")");
    out.clear();
    m.handle(player, lp.data(), lp.size(), now, &out);
    check(out.size() == 1, "andere Adresse bleibt unberührt");
    // Kaputtes und zu Großes wird verworfen.
    const uint64_t bad_before = m.stats().malformed;
    std::vector<uint8_t> junk(64, 0x41);
    out.clear();
    m.handle(player, junk.data(), junk.size(), now, &out);
    std::vector<uint8_t> huge = encode_list(1, 0);
    huge.resize(kMaxDatagram + 1);
    m.handle(player, huge.data(), huge.size(), now, &out);
    check(out.empty() && m.stats().malformed == bad_before + 2, "Unsinn und zu große Datagramme verworfen");
    m.expire(now + 100);
    check(m.tracked_addresses() == 0, "volle Eimer werden vergessen (Speicher bleibt klein)");
}

SACRED_TEST(net_host_client_memory) {
    MemNet net;
    net.loss = 0.10;
    const NetAddress HA = make_address(10, 0, 0, 1, 26180);
    MemEndpoint host_ep(net, HA);
    SessionSettings ss;
    ss.name = "Probe";
    ss.max_players = 3;
    ss.world_class = 1;
    NetIdentity hid;
    hid.name = "Host";
    hid.hero_class = 1;
    ConnectionConfig cc;
    cc.timeout = 3.0;
    NetHost host(host_ep, ss, hid, 1, cc);
    std::vector<std::unique_ptr<MemEndpoint>> eps;
    std::vector<std::unique_ptr<NetClient>> clients;
    auto add_client = [&](uint8_t last, uint32_t cls, const std::string& name, uint32_t mods) {
        eps.push_back(std::make_unique<MemEndpoint>(net, make_address(10, 0, 0, last, 50000)));
        NetIdentity id;
        id.name = name;
        id.hero_class = cls;
        id.mod_hash = mods;
        clients.push_back(std::make_unique<NetClient>(*eps.back(), HA, id, 100 + last, cc));
        clients.back()->connect_timeout = 3.0;
        clients.back()->reconnect_window = 10.0;
    };
    double t = 0;
    std::vector<NetEvent> host_events;
    auto run = [&](double seconds) {
        const double end = t + seconds;
        while (t < end) {
            t += 0.01;
            net.advance(t);
            host.update(t);
            for (NetEvent& e : host.take_events()) host_events.push_back(e);
            for (auto& c : clients) c->update(t);
        }
    };
    add_client(2, 2, "Gladiator", 0);
    add_client(3, 8, "Zwerg", 0);
    run(1.0);
    // Erst nach den beiden ersten klopfen zwei weitere an: die Sitzung hat 3 Plätze mit dem Host.
    add_client(4, 3, "Zuviel", 0);
    add_client(5, 4, "Andere Mods", 99);
    run(1.5);
    check(clients[0]->connected() && clients[1]->connected(), "zwei Spieler angenommen");
    check(clients[2]->state() == NetClient::State::Refused && clients[2]->failure() == "Sitzung voll",
          "dritter Spieler abgewiesen: Sitzung voll (" + std::string(clients[2]->state_text()) + ")");
    check(clients[3]->state() == NetClient::State::Refused && clients[3]->failure() == "andere Mods",
          "Spieler mit anderen Mods abgewiesen");
    check(host.player_count() == 3 && clients[0]->local_id() != clients[1]->local_id(), "eigene Spielernummern");
    check(clients[0]->session().name == "Probe" && clients[0]->session().world_class == 1,
          "Spieler kennt Sitzung und Feldzug des Hosts");
    bool sees = clients[0]->players().size() == 2 && clients[1]->players().size() == 2;
    check(sees, "jeder Spieler kennt die beiden anderen (Host und Mitspieler)");

    // Lagen
    HeroNetState hs;
    hs.x = 173000;
    hs.y = 135000;
    hs.floor = 1;
    host.set_local_state(hs);
    HeroNetState c0;
    c0.x = 173100;
    c0.y = 135050;
    c0.gait = 2;
    clients[0]->set_local_state(c0);
    run(1.0);
    HeroNetState seen;
    bool host_pos = false, mate_pos = false;
    for (const RemotePlayer& p : clients[1]->players()) {
        if (!p.states.sample(t, &seen)) continue;
        if (p.id == 0 && seen.x == hs.x && seen.floor == 1) host_pos = true;
        if (p.id == clients[0]->local_id() && seen.x == c0.x && seen.gait == 2) mate_pos = true;
    }
    check(host_pos && mate_pos, "Lagen von Host und Mitspieler kommen beim dritten an (10 % Verlust)");
    bool at_host = false;
    for (const RemotePlayer& p : host.players())
        if (p.id == clients[0]->local_id() && p.states.sample(t, &seen) && seen.x == c0.x) at_host = true;
    check(at_host, "Lage des Spielers kommt beim Host an");

    // Chat
    clients[0]->send_chat("Hallo zusammen");
    host.send_chat("Willkommen");
    run(1.0);
    int got_c1 = 0;
    for (const NetEvent& e : clients[1]->take_events())
        if (e.kind == NetEvent::Kind::Chat && (e.text == "Hallo zusammen" || e.text == "Willkommen")) ++got_c1;
    bool host_got = false;
    for (const NetEvent& e : host_events)
        if (e.kind == NetEvent::Kind::Chat && e.text == "Hallo zusammen" && e.name == "Gladiator") host_got = true;
    check(got_c1 == 2 && host_got, "Chat erreicht alle (über den Host weitergereicht, mit Namen)");

    // Zeitüberschreitung und Wiederverbinden: Spieler 0 ist 5 s abgeschnitten.
    const uint8_t id0 = clients[0]->local_id();
    clients[0]->take_events();
    // Abschneiden: der Spieler pumpt 5 s nicht, sein Eingang wird leer gehalten.
    const double cut_until = t + 5.0;
    bool host_lost = false;
    while (t < cut_until) {
        t += 0.01;
        net.advance(t);
        net.inbox[make_address(10, 0, 0, 2, 50000)].clear();
        host.update(t);
        for (NetEvent& e : host.take_events())
            if (e.kind == NetEvent::Kind::Left && e.player == id0) host_lost = true;
        clients[1]->update(t);
    }
    check(host_lost && host.player_count() == 2, "Host erkennt die Zeitüberschreitung des Spielers");
    run(4.0);
    bool lost = false, back = false;
    for (const NetEvent& e : clients[0]->take_events()) {
        if (e.kind == NetEvent::Kind::ConnectionLost) lost = true;
        if (e.kind == NetEvent::Kind::Reconnected) back = true;
    }
    check(lost && back && clients[0]->connected() && clients[0]->local_id() == id0 && host.player_count() == 3,
          "Spieler verbindet sich neu und bekommt dieselbe Nummer");

    // Trennen: Spieler geht, Host und der andere erfahren es.
    clients[1]->take_events();
    clients[0]->disconnect(t);
    run(1.0);
    bool left = false;
    for (const NetEvent& e : clients[1]->take_events())
        if (e.kind == NetEvent::Kind::Left && e.player == id0) left = true;
    check(left && host.player_count() == 2, "Trennen: der andere Spieler erfährt es");
    host.close(t);
    run(0.5);
    check(clients[1]->state() == NetClient::State::Closed, "Host beendet die Sitzung: Spieler getrennt");

    // Host nicht erreichbar.
    MemEndpoint lonely(net, make_address(10, 0, 0, 9, 50000));
    NetIdentity nid;
    NetClient nobody(lonely, make_address(10, 0, 0, 99, 26180), nid, 5, cc);
    nobody.connect_timeout = 2.0;
    for (double u = t; u < t + 3.0; u += 0.05) {
        net.advance(u);
        nobody.update(u);
    }
    check(nobody.state() == NetClient::State::Failed && !nobody.failure().empty(),
          "Host nicht erreichbar: Fehler nach der Wartezeit (" + nobody.failure() + ")");
}

SACRED_TEST(net_loopback) {
    // Echte Sockets auf 127.0.0.1 (keine Firewall-Abfrage, nichts nach außen), freie Ports.
    UdpSocket ms, hs, cs;
    std::string err;
    const NetAddress any_local = make_address(127, 0, 0, 1, 0);
    const bool opened = ms.open(any_local, &err) && hs.open(any_local, &err) && cs.open(any_local, &err);
    check(opened, "drei Sockets auf 127.0.0.1 " + err);
    if (!opened) return;
    check(ms.local_address().ip == 0x7f000001u && ms.local_address().port != 0,
          "Master auf " + ms.local_address().to_string());
    MasterRegistry master;
    SessionSettings ss;
    ss.name = "Loopback";
    ss.max_players = 4;
    ss.world_class = 3;
    NetIdentity hid;
    hid.name = "Gastgeber";
    hid.hero_class = 3;
    NetHost host(hs, ss, hid, 11);
    host.set_master(ms.local_address());
    SessionBrowser browser(cs, ms.local_address(), 0, 12);
    std::unique_ptr<NetClient> client;
    auto pump_master = [&](double now) {
        Datagram d;
        std::vector<Datagram> out;
        while (ms.receive(&d)) {
            out.clear();
            master.handle(d.addr, d.data.data(), d.data.size(), now, &out);
            for (const Datagram& o : out) ms.send(o.addr, o.data);
        }
    };
    const double t0 = wall_seconds();
    bool listed = false, joined = false, pos = false, chat = false, registered = false;
    double listed_at = -1, joined_at = -1, pos_at = -1;
    BrowserEntry entry;
    HeroNetState hstate;
    hstate.x = 176700;
    hstate.y = 134800;
    hstate.gait = 2;
    host.set_local_state(hstate);
    bool refreshed = false;
    while (wall_seconds() - t0 < 8.0 && !(pos && chat)) {
        const double now = wall_seconds();
        pump_master(now);
        host.update(now);
        for (const NetEvent& e : host.take_events()) {
            if (e.kind == NetEvent::Kind::MasterRegistered) registered = true;
            if (e.kind == NetEvent::Kind::Chat && e.text == "Hallo vom Gast") chat = true;
        }
        if (!client) {
            if (registered && !refreshed) {
                browser.refresh(now);
                refreshed = true;
            }
            browser.update(now);
            if (browser.status() == SessionBrowser::Status::Done && !browser.entries().empty() &&
                browser.entries()[0].ping_ms >= 0) {
                entry = browser.entries()[0];
                listed = entry.listing.name == "Loopback" && entry.address == hs.local_address() &&
                         entry.listing.players == 1 && entry.listing.world_class == 3;
                listed_at = now - t0;
                NetIdentity cid;
                cid.name = "Gast";
                cid.hero_class = 2;
                client = std::make_unique<NetClient>(cs, entry.address, cid, 13);
                client->set_introduction(ms.local_address(), entry.listing.id);
            }
        } else {
            client->update(now);
            for (const NetEvent& e : client->take_events())
                if (e.kind == NetEvent::Kind::Connected) {
                    joined = true;
                    joined_at = now - t0;
                    HeroNetState cst;
                    cst.x = 176750;
                    cst.y = 134850;
                    client->set_local_state(cst);
                    client->send_chat("Hallo vom Gast");
                }
            for (const RemotePlayer& p : client->players()) {
                HeroNetState s;
                if (!pos && p.id == 0 && p.states.sample(now, &s) && s.x == hstate.x && s.gait == 2) {
                    pos = true;
                    pos_at = now - t0;
                }
            }
        }
        hs.wait(1);
    }
    std::printf(
        "     angemeldet %s, in der Liste nach %.0f ms (Ping %.1f ms), beigetreten nach %.0f ms, Lage nach %.0f ms\n",
        registered ? "ja" : "nein", listed_at * 1000, entry.ping_ms, joined_at * 1000, pos_at * 1000);
    check(registered, "Host beim Master angemeldet");
    check(listed, "Sitzung erscheint in der Liste der Spielsuche mit Ping");
    check(joined && host.player_count() == 2, "Spieler tritt über die Liste bei");
    check(pos, "Lage des Hosts kommt beim Spieler an");
    check(chat, "Chat des Spielers kommt beim Host an");
    bool host_sees = false;
    for (const RemotePlayer& p : host.players()) {
        HeroNetState s;
        host_sees = host_sees ||
                    (p.name == "Gast" && p.hero_class == 2 && p.states.sample(wall_seconds(), &s) && s.x == 176750.0f);
    }
    check(host_sees, "Lage und Klasse des Spielers kommen beim Host an");
    check(master.stats().joins >= 1, "Beitritt über den Master vermittelt (Lochstanzen)");
    host.close(wall_seconds());
    const double tc = wall_seconds();
    while (wall_seconds() - tc < 0.5 && !master.sessions().empty()) {
        pump_master(wall_seconds());
        ms.wait(5);
    }
    check(master.sessions().empty(), "Host meldet die Sitzung beim Beenden ab");
}

// GET /hosts des Lobby-Kerns (HANDBUCH 40): was ein Host öffentlich zeigt, nie eine Adresse.
SACRED_TEST(net_master_describe) {
    RegisterMsg info;
    info.name = "Ancaria";
    info.campaign = 1;
    info.difficulty = 2;
    info.players = 2;
    info.max_players = 4;
    std::vector<re::lobby::HostField> fields;
    MasterProtocol::describe(info, &fields);
    check(fields.size() == 5, "fünf Felder: Name, Kampagne, Schwierigkeit, Spieler, Höchstzahl");
    check(fields[0].name == "name" && fields[0].text == "Ancaria", "der Name des Spiels");
    check(fields[1].text == "underworld", "die Kampagne als Wort");
    check(fields[3].is_number && fields[3].number == 2 && fields[4].number == 4, "Spielerzahl und Höchstzahl");
    for (const re::lobby::HostField& f : fields)
        check(f.name.find("ip") == std::string::npos && f.name.find("port") == std::string::npos,
              "kein Feld trägt eine Adresse");
}
