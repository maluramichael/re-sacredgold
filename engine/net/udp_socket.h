#pragma once
// UDP über Winsock 2 (ws2_32, auf jedem Windows XP vorhanden) bzw. BSD-Sockets unter Linux (Master-Server).
// Nur Funktionen, die XP SP3 kennt: socket, bind, sendto, recvfrom, select, ioctlsocket, inet_addr,
// gethostbyname, getsockname. Kein inet_pton, kein getaddrinfo unter Windows (Namen über gethostbyname).
// Nur IPv4 (das reicht für diese Stufe, docs/module-net.md "Entscheidungen").
//
// Die Windows-Header bleiben in udp_socket.cpp; der Kopf hält den Socket als Ganzzahl.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sacred::net {

// IPv4-Adresse mit Port, beides in Rechnerreihenfolge (0x7F000001 = 127.0.0.1).
struct NetAddress {
    uint32_t ip = 0;
    uint16_t port = 0;

    bool valid() const { return port != 0; }
    bool operator==(const NetAddress& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const NetAddress& o) const { return !(*this == o); }
    bool operator<(const NetAddress& o) const { return ip != o.ip ? ip < o.ip : port < o.port; }
    std::string to_string() const;      // "a.b.c.d:port"
    std::string ip_string() const;      // "a.b.c.d"
};

inline NetAddress make_address(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t port) {
    NetAddress n;
    n.ip = (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(c) << 8) | d;
    n.port = port;
    return n;
}

// "a.b.c.d:port", "name:port" oder ohne Port (dann default_port). Namen werden aufgelöst (blockiert kurz).
// false mit deutscher Meldung in *error, wenn der Text keine Adresse ist oder der Name nicht auflösbar.
bool parse_address(const std::string& text, uint16_t default_port, NetAddress* out, std::string* error = nullptr);
// Nur "a.b.c.d" (ohne Port, ohne Namen); false sonst.
bool parse_ipv4(const std::string& text, uint32_t* out);

// Winsock einschalten (gezählt, beliebig oft). Unter Linux ohne Wirkung.
bool net_startup();
void net_shutdown();

// Ein Datagramm mit Absender bzw. Ziel.
struct Datagram {
    NetAddress addr;
    std::vector<uint8_t> data;
};

// Etwas, das Datagramme verschickt und empfängt: der UDP-Socket oder im Test eine Verbindung im Speicher.
class DatagramTransport {
public:
    virtual ~DatagramTransport() = default;
    virtual bool send(const NetAddress& to, const uint8_t* data, size_t n) = 0;
    // Nicht blockierend: false, wenn nichts ansteht.
    virtual bool receive(Datagram* out) = 0;
    virtual NetAddress local_address() const = 0;
    bool send(const NetAddress& to, const std::vector<uint8_t>& d) { return send(to, d.data(), d.size()); }
};

class UdpSocket : public DatagramTransport {
public:
    UdpSocket();
    ~UdpSocket() override;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Bindet an bind.ip (0 = alle Schnittstellen, für Tests 127.0.0.1) und bind.port (0 = frei wählen),
    // nicht blockierend. false mit Meldung.
    bool open(const NetAddress& bind, std::string* error = nullptr);
    void close();
    bool is_open() const;

    using DatagramTransport::send;
    bool send(const NetAddress& to, const uint8_t* data, size_t n) override;
    bool receive(Datagram* out) override;
    // Adresse, an die gebunden ist (mit dem gewählten Port).
    NetAddress local_address() const override { return local_; }
    // Wartet höchstens ms Millisekunden auf ein Datagramm (select). true, wenn eins ansteht.
    bool wait(int ms);

    uint64_t sent_packets() const { return sent_; }
    uint64_t received_packets() const { return received_; }

private:
    intptr_t sock_;
    NetAddress local_;
    bool started_ = false;
    uint64_t sent_ = 0, received_ = 0;
};

}  // namespace sacred::net
