#pragma once
// Logik des Master-Servers ohne Netz (Paket net, Programm master_server/): Sitzungen anmelden und auffrischen,
// Ablauf nach Zeit, Liste in Seiten, Vermittlung beim Beitreten (Lochstanzen), Schutz gegen Missbrauch. handle()
// bekommt ein Datagramm mit Absender und gibt die Antworten zurück; so prüft tests/test_net.cpp alles ohne Socket,
// und master_server/main.cpp ist nur die Schleife um einen UdpSocket. Baut ohne Windows-Header auch unter Linux.
//
// Schutz (docs/module-net.md "Sicherheit"):
//   - Datagramme über kMaxDatagram, mit falscher Kennung, falscher Version oder kaputtem Inhalt werden verworfen.
//   - Anfragen je IPv4-Adresse mit Eimer-Verfahren begrenzt (Vorgabe 10 je Sekunde, 30 auf einmal); darüber
//     wird still verworfen (keine Antwort an womöglich gefälschte Absender).
//   - Höchstens max_sessions Sitzungen insgesamt und max_per_address je Adresse; Namen auf 32 Byte gekürzt und
//     von Steuerzeichen befreit.
//   - Liste-Anfragen müssen kListRequestBytes groß sein, eine Antwortseite hat höchstens kListPageSize Einträge.
//   - Eine Sitzung ändern oder abmelden darf nur, wer ihren Schlüssel kennt und von derselben Adresse kommt.
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "net/protocol.h"
#include "net/udp_socket.h"

namespace sacred::net {

struct MasterConfig {
    double expiry = 30.0;           // Sekunden ohne Lebenszeichen, dann fällt die Sitzung aus der Liste
    uint16_t refresh_seconds = 10;  // Takt der Lebenszeichen, den der Master den Hosts nennt
    size_t max_sessions = 512;
    size_t max_per_address = 4;
    double rate_per_second = 10;
    double rate_burst = 30;
    size_t max_tracked_addresses = 16384;
};

struct MasterSession {
    uint32_t id = 0;
    NetAddress host;
    RegisterMsg info;
    double created = 0, last_seen = 0;
};

struct MasterStats {
    uint64_t requests = 0, rate_limited = 0, malformed = 0, registered = 0, refreshed = 0, unregistered = 0,
             expired = 0, lists = 0, joins = 0, refused = 0;
};

// Eimer je Adresse: rate Marken je Sekunde, höchstens burst; jede Anfrage kostet eine.
class RateLimiter {
public:
    RateLimiter(double rate, double burst, size_t max_entries) : rate_(rate), burst_(burst), max_(max_entries) {}
    bool allow(uint32_t ip, double now);
    // Vergisst Adressen, deren Eimer wieder voll ist.
    void prune(double now);
    size_t size() const { return buckets_.size(); }

private:
    struct Bucket {
        double tokens = 0, last = 0;
    };
    double rate_, burst_;
    size_t max_;
    std::unordered_map<uint32_t, Bucket> buckets_;
};

class MasterRegistry {
public:
    explicit MasterRegistry(const MasterConfig& cfg = MasterConfig());

    // Ein Datagramm vom Absender from; Antworten an out (Ziel und Inhalt).
    void handle(const NetAddress& from, const uint8_t* data, size_t n, double now, std::vector<Datagram>* out);
    // Abgelaufene Sitzungen und volle Eimer vergessen (etwa jede Sekunde aufrufen).
    void expire(double now);

    const std::vector<MasterSession>& sessions() const { return sessions_; }
    const MasterStats& stats() const { return stats_; }
    const MasterConfig& config() const { return cfg_; }
    size_t tracked_addresses() const { return limiter_.size(); }

private:
    MasterSession* find_key(uint64_t key);
    void reply(const NetAddress& to, std::vector<uint8_t> data, std::vector<Datagram>* out);

    MasterConfig cfg_;
    RateLimiter limiter_;
    std::vector<MasterSession> sessions_;
    uint32_t next_id_ = 1;
    MasterStats stats_;
};

}  // namespace sacred::net
