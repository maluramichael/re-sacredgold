#pragma once
// Eine Verbindung zwischen zwei Engines über Datagramme (Paket net): zuverlässige Nachrichten in Reihenfolge
// (Beitreten, Chat, Spieler kommt und geht) und unzuverlässige (Lagen der Helden, Pings). Ohne Socket: receive()
// nimmt eingetroffene Pakete, poll() liefert, was jetzt zu senden ist. So prüft tests/test_net.cpp die
// Zuverlässigkeit über eine verlustbehaftete Verbindung im Speicher.
//
// Verfahren (eigene Festlegung, docs/module-net.md "Zuverlässigkeit"):
//   - Jede zuverlässige Nachricht bekommt eine laufende 16-Bit-Nummer und liegt im Sendepuffer, bis die
//     Gegenseite sie bestätigt. Jedes Paket trägt im Kopf die höchste lückenlos empfangene Nummer (kumulative
//     Bestätigung). Unbestätigte Nachrichten gehen nach der Wartezeit (1,5 x Laufzeit + 30 ms, 0,1 bis 1 s)
//     erneut hinaus.
//   - Der Empfänger liefert zuverlässige Nachrichten genau einmal und in Reihenfolge; vorauseilende puffert er
//     (bis 256 Nummern), doppelte verwirft er, bestätigt aber erneut.
//   - Unzuverlässige Nachrichten tragen eine eigene laufende Nummer; ältere als die neueste werden verworfen.
//   - Ohne anderen Verkehr ein Ack-Paket nach empfangenen zuverlässigen Nachrichten; jede Sekunde ein Ping
//     (Lebenszeichen, Laufzeit). Nach timeout Sekunden ohne Paket gilt die Verbindung als verloren.
#include <cstdint>
#include <deque>
#include <map>
#include <vector>

#include "net/protocol.h"

namespace sacred::net {

struct ConnectionConfig {
    double timeout = 10.0;   // Sekunden ohne Paket bis "verloren"
    double keepalive = 1.0;  // Ping, wenn so lange nichts gesendet wurde
    double resend_min = 0.10;
    double resend_max = 1.00;
    double resend_initial = 0.25;
    size_t max_pending = 512;  // zuverlässige Nachrichten im Sendepuffer
};

struct ConnectionStats {
    uint64_t sent = 0, resent = 0, received = 0, duplicates = 0, out_of_order = 0, dropped_old = 0, acks = 0;
    // Unreliable packets of the other side: sent as their numbers tell, and arrived. The difference got lost.
    uint64_t expected = 0, arrived = 0;
};

// Eine angekommene Nachricht (zuverlässig in Reihenfolge oder unzuverlässig, sobald sie da ist).
struct Delivered {
    MsgType type = MsgType::Ack;
    bool reliable = false;
    std::vector<uint8_t> body;
};

class Connection {
public:
    explicit Connection(uint32_t session = 0, const ConnectionConfig& cfg = ConnectionConfig());

    void set_session(uint32_t s) { session_ = s; }
    uint32_t session() const { return session_; }

    // Zuverlässig: in den Sendepuffer, geht beim nächsten poll() hinaus. false, wenn der Puffer voll ist.
    bool send_reliable(MsgType type, const std::vector<uint8_t>& body);
    // Unzuverlässig: sofort als Paket nach out.
    void send_unreliable(MsgType type, const std::vector<uint8_t>& body, double now,
                         std::vector<std::vector<uint8_t>>* out);

    // Ein Paket mit gelesenem Kopf (Sitzung schon geprüft); fertige Nachrichten nach out (Ping beantwortet die
    // Verbindung selbst, Ack und Pong werden nicht geliefert).
    void receive(const PacketHeader& h, const uint8_t* body, size_t n, double now, std::vector<Delivered>* out);
    // Was jetzt hinaus muss: neue und fällige zuverlässige Nachrichten, Bestätigung, Lebenszeichen, Pong.
    void poll(double now, std::vector<std::vector<uint8_t>>* out);

    void touch(double now) { last_recv_ = now; }
    bool timed_out(double now) const { return now - last_recv_ > cfg_.timeout; }
    double last_receive() const { return last_recv_; }
    double rtt() const { return rtt_; }  // geglättete Laufzeit in Sekunden (< 0: noch keine Messung)
    size_t pending() const { return pending_.size(); }
    const ConnectionStats& stats() const { return stats_; }

private:
    struct Pending {
        uint16_t seq = 0;
        MsgType type = MsgType::Ack;
        std::vector<uint8_t> body;
        double first_send = -1, last_send = -1;
        int sends = 0;
    };
    std::vector<uint8_t> make(MsgType type, bool reliable, uint16_t seq, const std::vector<uint8_t>& body);
    double resend_after() const;
    void sample_rtt(double s);
    void count_loss(uint16_t seq);
    void deliver(MsgType type, std::vector<uint8_t> body, std::vector<Delivered>* out);

    uint32_t session_;
    ConnectionConfig cfg_;
    uint16_t next_rel_ = 1;   // nächste eigene zuverlässige Nummer
    uint16_t recv_next_ = 1;  // erwartete zuverlässige Nummer der Gegenseite
    uint16_t next_unrel_ = 1;
    uint16_t last_unrel_ = 0;
    bool have_unrel_ = false;
    uint16_t last_counted_ = 0;  // like last_unrel_, but with the acks, which take a number too
    std::deque<Pending> pending_;
    std::map<uint16_t, Delivered> early_;  // vorauseilende zuverlässige Nachrichten
    bool ack_due_ = false;
    std::vector<uint32_t> pongs_due_;
    double last_send_ = -1e9, last_recv_ = 0, last_ping_ = -1e9;
    double rtt_ = -1;
    ConnectionStats stats_;
};

}  // namespace sacred::net
