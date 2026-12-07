#include "net/udp_socket.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
// winsock2.h vor allem anderen aus Windows (WIN32_LEAN_AND_MEAN hält das alte winsock.h aus windows.h fern).
#include <winsock2.h>
using SockLen = int;
using NativeSocket = SOCKET;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SockLen = socklen_t;
using NativeSocket = int;
#endif

namespace sacred::net {
namespace {

constexpr intptr_t kNoSocket = -1;

NativeSocket native(intptr_t s) {
    return static_cast<NativeSocket>(s);
}

#ifdef _WIN32
int g_wsa_users = 0;
#endif

sockaddr_in to_sockaddr(const NetAddress& a) {
    sockaddr_in sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(a.port);
    sa.sin_addr.s_addr = htonl(a.ip);
    return sa;
}

NetAddress from_sockaddr(const sockaddr_in& sa) {
    NetAddress a;
    a.ip = ntohl(sa.sin_addr.s_addr);
    a.port = ntohs(sa.sin_port);
    return a;
}

int last_error() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

}  // namespace

std::string NetAddress::ip_string() const {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return buf;
}

std::string NetAddress::to_string() const {
    return ip_string() + ":" + std::to_string(port);
}

bool parse_ipv4(const std::string& text, uint32_t* out) {
    // Eigene Zerlegung statt inet_addr: inet_addr nimmt auch "1.2" oder Oktalzahlen und meldet 255.255.255.255
    // nicht als Fehler.
    uint32_t v = 0;
    int parts = 0;
    size_t i = 0;
    while (parts < 4) {
        if (i >= text.size() || text[i] < '0' || text[i] > '9') return false;
        uint32_t n = 0;
        size_t digits = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            n = n * 10 + uint32_t(text[i] - '0');
            if (++digits > 3 || n > 255) return false;
            ++i;
        }
        v = (v << 8) | n;
        ++parts;
        if (parts < 4) {
            if (i >= text.size() || text[i] != '.') return false;
            ++i;
        }
    }
    if (i != text.size()) return false;
    *out = v;
    return true;
}

bool parse_address(const std::string& text, uint16_t default_port, NetAddress* out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::string host = text;
    while (!host.empty() && (host.back() == ' ' || host.back() == '\t' || host.back() == '\r')) host.pop_back();
    while (!host.empty() && (host.front() == ' ' || host.front() == '\t')) host.erase(host.begin());
    if (host.empty()) return fail("keine Adresse angegeben");
    uint32_t port = default_port;
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos) {
        const std::string p = host.substr(colon + 1);
        host = host.substr(0, colon);
        if (p.empty() || p.size() > 5) return fail("Port fehlt oder ist zu lang: \"" + text + "\"");
        port = 0;
        for (char c : p) {
            if (c < '0' || c > '9') return fail("Port ist keine Zahl: \"" + p + "\"");
            port = port * 10 + uint32_t(c - '0');
        }
    }
    if (port == 0 || port > 65535) return fail("Port außerhalb 1 bis 65535");
    if (host.empty()) return fail("Rechnername fehlt");
    NetAddress a;
    a.port = uint16_t(port);
    if (parse_ipv4(host, &a.ip)) {
        *out = a;
        return true;
    }
    for (char c : host) {
        const bool okc =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
        if (!okc) return fail("ungültiger Rechnername \"" + host + "\"");
    }
    if (!net_startup()) return fail("Winsock nicht verfügbar");
    bool found = false;
#ifdef _WIN32
    // gethostbyname: auf XP vorhanden; getaddrinfo gäbe es erst mit ws2tcpip und ist hier nicht nötig (nur IPv4).
    const hostent* he = gethostbyname(host.c_str());
    if (he && he->h_addrtype == AF_INET && he->h_addr_list && he->h_addr_list[0]) {
        in_addr ia;
        std::memcpy(&ia, he->h_addr_list[0], sizeof(ia));
        a.ip = ntohl(ia.s_addr);
        found = true;
    }
#else
    addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) == 0 && res) {
        const sockaddr_in* sa = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
        a.ip = ntohl(sa->sin_addr.s_addr);
        found = true;
        freeaddrinfo(res);
    }
#endif
    net_shutdown();
    if (!found) return fail("Rechnername \"" + host + "\" nicht gefunden");
    *out = a;
    return true;
}

bool net_startup() {
#ifdef _WIN32
    if (g_wsa_users == 0) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    }
    ++g_wsa_users;
#endif
    return true;
}

void net_shutdown() {
#ifdef _WIN32
    if (g_wsa_users > 0 && --g_wsa_users == 0) WSACleanup();
#endif
}

UdpSocket::UdpSocket() : sock_(kNoSocket) {}

UdpSocket::~UdpSocket() {
    close();
}

bool UdpSocket::is_open() const {
    return sock_ != kNoSocket;
}

bool UdpSocket::open(const NetAddress& bind_to, std::string* error) {
    close();
    auto fail = [&](const char* what) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s an %s (Fehler %d)", what, bind_to.to_string().c_str(), last_error());
        if (error) *error = buf;
        close();
        return false;
    };
    if (!net_startup()) {
        if (error) *error = "Winsock nicht verfügbar";
        return false;
    }
    started_ = true;
#ifdef _WIN32
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return fail("socket fehlgeschlagen");
    sock_ = static_cast<intptr_t>(s);
#else
    const int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) return fail("socket fehlgeschlagen");
    sock_ = s;
#endif
    const sockaddr_in sa = to_sockaddr(bind_to);
    if (::bind(native(sock_), reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)) != 0)
        return fail("bind fehlgeschlagen");
#ifdef _WIN32
    u_long nb = 1;
    if (ioctlsocket(native(sock_), FIONBIO, &nb) != 0) return fail("ioctlsocket fehlgeschlagen");
#else
    const int fl = fcntl(native(sock_), F_GETFL, 0);
    if (fl < 0 || fcntl(native(sock_), F_SETFL, fl | O_NONBLOCK) != 0) return fail("fcntl fehlgeschlagen");
#endif
    sockaddr_in got;
    SockLen len = sizeof(got);
    std::memset(&got, 0, sizeof(got));
    if (getsockname(native(sock_), reinterpret_cast<sockaddr*>(&got), &len) != 0)
        return fail("getsockname fehlgeschlagen");
    local_ = from_sockaddr(got);
    if (local_.ip == 0) local_.ip = bind_to.ip;
    return true;
}

void UdpSocket::close() {
    if (sock_ != kNoSocket) {
#ifdef _WIN32
        closesocket(native(sock_));
#else
        ::close(native(sock_));
#endif
        sock_ = kNoSocket;
    }
    if (started_) {
        net_shutdown();
        started_ = false;
    }
}

bool UdpSocket::send(const NetAddress& to, const uint8_t* data, size_t n) {
    if (sock_ == kNoSocket || !to.valid() || n == 0) return false;
    const sockaddr_in sa = to_sockaddr(to);
    const int r = int(::sendto(native(sock_), reinterpret_cast<const char*>(data), int(n), 0,
                               reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)));
    if (r != int(n)) return false;
    ++sent_;
    return true;
}

bool UdpSocket::receive(Datagram* out) {
    if (sock_ == kNoSocket) return false;
    uint8_t buf[2048];
    // Mehrere Versuche: Windows meldet nach einem Versand an einen geschlossenen Port beim nächsten recvfrom
    // WSAECONNRESET (ICMP "Port nicht erreichbar"); das betrifft nur dieses eine Ergebnis.
    for (int tries = 0; tries < 16; ++tries) {
        sockaddr_in from;
        SockLen len = sizeof(from);
        std::memset(&from, 0, sizeof(from));
        const int r = int(::recvfrom(native(sock_), reinterpret_cast<char*>(buf), int(sizeof(buf)), 0,
                                     reinterpret_cast<sockaddr*>(&from), &len));
        if (r < 0) {
            const int e = last_error();
#ifdef _WIN32
            if (e == WSAECONNRESET || e == WSAEMSGSIZE) continue;
#else
            if (e == ECONNREFUSED || e == EINTR) continue;
#endif
            return false;  // nichts da (EWOULDBLOCK) oder echter Fehler
        }
        out->addr = from_sockaddr(from);
        out->data.assign(buf, buf + r);
        ++received_;
        return true;
    }
    return false;
}

bool UdpSocket::wait(int ms) {
    if (sock_ == kNoSocket) return false;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(native(sock_), &set);
    timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    const int r = ::select(int(native(sock_)) + 1, &set, nullptr, nullptr, &tv);
    return r > 0;
}

}  // namespace sacred::net
