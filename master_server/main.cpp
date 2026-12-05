// re-sacredgold-master: Master-Server für die Spielsuche von re-sacredgold (docs/module-net.md "Master-Server").
// Hosts melden ihre Sitzungen an und frischen sie alle 10 s auf, Spieler fragen die Liste ab und lassen sich beim
// Beitreten vermitteln (Lochstanzen). Die ganze Logik steckt in engine/net/master.cpp; dies ist nur die Schleife
// um einen UDP-Socket. Baut unter Windows mit dem Projekt (tools/build.ps1) und unter Linux allein
// (master_server/CMakeLists.txt oder master_server/Makefile), ohne Windows-Header und ohne Fremdbibliotheken.
//
//   re-sacredgold-master [-bind <ip>] [-port <n>] [-expiry <s>] [-max-sessions <n>] [-max-per-address <n>]
//                        [-rate <je s>] [-burst <n>] [-status <s>] [-quit <s>] [-log-addresses]
//
// Vorgaben: an alle Schnittstellen (0.0.0.0), UDP-Port 26181, Ablauf nach 30 s ohne Lebenszeichen, 512 Sitzungen,
// 4 je Adresse, 10 Anfragen je Sekunde und Adresse (30 auf einmal). Adressen erscheinen im Protokoll nur mit
// -log-addresses (sonst mit unkenntlich gemachtem letzten Teil).
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "net/master.h"
#include "net/protocol.h"
#include "net/udp_socket.h"

namespace {

volatile std::sig_atomic_t g_stop = 0;

void on_signal(int) { g_stop = 1; }

double clock_seconds() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

void log_line(const std::string& msg) {
    char stamp[32];
    const std::time_t t = std::time(nullptr);
    std::tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);
    std::printf("%s %s\n", stamp, msg.c_str());
    std::fflush(stdout);
}

std::string show(const sacred::net::NetAddress& a, bool full) {
    if (full) return a.to_string();
    // Letzter Teil unkenntlich: genug, um Hosts im Protokoll zu unterscheiden, ohne Adressen zu sammeln.
    sacred::net::NetAddress m = a;
    m.ip &= 0xffffff00u;
    std::string s = m.ip_string();
    s = s.substr(0, s.rfind('.')) + ".x:" + std::to_string(a.port);
    return s;
}

bool arg_number(int argc, char** argv, int& i, double* out) {
    if (i + 1 >= argc) return false;
    char* end = nullptr;
    const double v = std::strtod(argv[i + 1], &end);
    if (!end || *end != 0) return false;
    *out = v;
    ++i;
    return true;
}

void usage() {
    std::printf(
        "re-sacredgold-master [-bind <ip>] [-port <n>] [-expiry <s>] [-max-sessions <n>] [-max-per-address <n>]\n"
        "                     [-rate <je s>] [-burst <n>] [-status <s>] [-quit <s>] [-log-addresses]\n");
}

}  // namespace

int main(int argc, char** argv) {
    using namespace sacred::net;
    MasterConfig cfg;
    NetAddress bind_to;
    bind_to.port = kDefaultMasterPort;
    double status_every = 60, quit_after = 0;
    bool log_addresses = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        double v = 0;
        if (a == "-bind" && i + 1 < argc) {
            if (!parse_ipv4(argv[++i], &bind_to.ip)) {
                std::fprintf(stderr, "-bind erwartet eine IPv4-Adresse (a.b.c.d)\n");
                return 2;
            }
        } else if (a == "-port" && arg_number(argc, argv, i, &v) && v >= 1 && v <= 65535) {
            bind_to.port = uint16_t(v);
        } else if (a == "-expiry" && arg_number(argc, argv, i, &v) && v >= 5) {
            cfg.expiry = v;
        } else if (a == "-max-sessions" && arg_number(argc, argv, i, &v) && v >= 1) {
            cfg.max_sessions = size_t(v);
        } else if (a == "-max-per-address" && arg_number(argc, argv, i, &v) && v >= 1) {
            cfg.max_per_address = size_t(v);
        } else if (a == "-rate" && arg_number(argc, argv, i, &v) && v > 0) {
            cfg.rate_per_second = v;
        } else if (a == "-burst" && arg_number(argc, argv, i, &v) && v >= 1) {
            cfg.rate_burst = v;
        } else if (a == "-status" && arg_number(argc, argv, i, &v) && v >= 0) {
            status_every = v;
        } else if (a == "-quit" && arg_number(argc, argv, i, &v) && v > 0) {
            quit_after = v;
        } else if (a == "-log-addresses") {
            log_addresses = true;
        } else if (a == "-h" || a == "--help" || a == "-help") {
            usage();
            return 0;
        } else {
            std::fprintf(stderr, "unbekannte oder unvollständige Option: %s\n", a.c_str());
            usage();
            return 2;
        }
    }
    if (cfg.refresh_seconds * 2 >= cfg.expiry) cfg.refresh_seconds = uint16_t(cfg.expiry / 3 < 2 ? 2 : cfg.expiry / 3);

    UdpSocket sock;
    std::string err;
    if (!sock.open(bind_to, &err)) {
        std::fprintf(stderr, "Master-Server: %s\n", err.c_str());
        return 1;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    log_line("re-sacredgold-master hört auf UDP " + sock.local_address().to_string() + " (Protokoll " +
             std::to_string(kProtocolVersion) + ")");

    MasterRegistry reg(cfg);
    std::vector<Datagram> out;
    Datagram d;
    double last_expire = 0, last_status = 0;
    size_t known = 0;
    while (!g_stop) {
        sock.wait(250);
        const double now = clock_seconds();
        if (quit_after > 0 && now > quit_after) break;
        int budget = 1024;
        while (budget-- > 0 && sock.receive(&d)) {
            out.clear();
            const MasterStats before = reg.stats();
            reg.handle(d.addr, d.data.data(), d.data.size(), now, &out);
            for (const Datagram& o : out) sock.send(o.addr, o.data);
            if (reg.stats().registered != before.registered)
                log_line("Sitzung angemeldet von " + show(d.addr, log_addresses) + " (" +
                         std::to_string(reg.sessions().size()) + " in der Liste)");
            if (reg.stats().unregistered != before.unregistered)
                log_line("Sitzung abgemeldet von " + show(d.addr, log_addresses));
            if (reg.stats().rate_limited != before.rate_limited && reg.stats().rate_limited % 100 == 1)
                log_line("Rate-Limit greift für " + show(d.addr, log_addresses));
        }
        if (now - last_expire >= 1.0) {
            last_expire = now;
            const uint64_t ex = reg.stats().expired;
            reg.expire(now);
            if (reg.stats().expired != ex)
                log_line(std::to_string(reg.stats().expired - ex) + " Sitzung(en) abgelaufen, " +
                         std::to_string(reg.sessions().size()) + " in der Liste");
        }
        if (status_every > 0 && (now - last_status >= status_every || reg.sessions().size() != known)) {
            last_status = now;
            known = reg.sessions().size();
            const MasterStats& s = reg.stats();
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "%zu Sitzungen, Anfragen %llu, Listen %llu, Beitritte %llu, verworfen %llu (Rate) %llu (kaputt)",
                          reg.sessions().size(), static_cast<unsigned long long>(s.requests),
                          static_cast<unsigned long long>(s.lists), static_cast<unsigned long long>(s.joins),
                          static_cast<unsigned long long>(s.rate_limited), static_cast<unsigned long long>(s.malformed));
            log_line(std::string("Stand: ") + buf);
        }
    }
    log_line("re-sacredgold-master beendet");
    return 0;
}
