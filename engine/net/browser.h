#pragma once
// Spielsuche (Paket net): fragt den Master-Server nach der Liste der Sitzungen (alle Seiten) und misst die
// Laufzeit zu jedem Host mit einem Ping ohne Sitzung (der Host antwortet gleich groß). Läuft über denselben
// Transport, mit dem der Spieler danach beitritt; das Ping öffnet dabei schon die eigene NAT-Zuordnung zum Host.
#include <cstdint>
#include <string>
#include <vector>

#include "net/peers.h"
#include "net/protocol.h"
#include "net/udp_socket.h"

namespace sacred::net {

struct BrowserEntry {
    ListingEntry listing;
    NetAddress address;
    double ping_ms = -1;     // < 0: noch keine Antwort
    bool compatible = true;  // gleicher Engine-Stand und gleiche Mods
};

class SessionBrowser {
public:
    enum class Status : uint8_t { Idle, NoMaster, Waiting, Done, NoAnswer };

    SessionBrowser(DatagramTransport& t, const NetAddress& master, uint32_t mod_hash, uint32_t seed);

    // Liste neu anfordern (die alte bleibt sichtbar, bis die neue da ist).
    void refresh(double now);
    void update(double now);

    Status status() const { return status_; }
    std::string status_text() const;
    const std::vector<BrowserEntry>& entries() const { return entries_; }
    const NetAddress& master() const { return master_; }
    double answer_timeout = 3.0;

private:
    void request_page(uint16_t page, double now);
    void send_pings(double now);

    DatagramTransport& t_;
    NetAddress master_;
    uint32_t mod_hash_;
    NetRandom rng_;
    Status status_ = Status::Idle;
    uint32_t nonce_ = 0;
    uint16_t next_page_ = 0, pages_ = 0;
    int tries_ = 0;
    double asked_ = 0;
    std::vector<BrowserEntry> entries_, pending_;
    double ping_sent_ = -1e9;
    int ping_rounds_ = 0;
    double start_ = -1;
};

}  // namespace sacred::net
