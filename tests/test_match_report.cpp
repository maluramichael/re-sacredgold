// The anonymous match report of the host (net/match_reporter.h): what it measures and when it is sent.
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "net/match_reporter.h"
#include "net/peers.h"
#include "net_memory.h"

using sacred::test::check;
using Ending = re::match::Ending;

namespace {

// Loses every n-th packet it sends, once it is told to.
class LossyEnd : public End {
public:
    using End::End;
    using End::send;
    void lose_every(int n) { lose_every_ = n; }
    bool send(const net::NetAddress& to, const uint8_t* d, size_t n) override {
        if (lose_every_ && ++sent_ % lose_every_ == 0) return true;
        return End::send(to, d, n);
    }

private:
    int lose_every_ = 0;
    int sent_ = 0;
};

// A host with its reporter and one player, 20 frames a second.
struct Match {
    Wire wire;
    End host_end{wire, 1};
    LossyEnd guest_end{wire, 2};
    net::NetHost host{host_end, session(), net::NetIdentity(), 7};
    net::NetClient guest{guest_end, host_end.local_address(), net::NetIdentity(), 8};
    net::MatchReporter reporter;
    double now = 0;

    static net::SessionSettings session() {
        net::SessionSettings s;
        s.underworld = true;
        return s;
    }
    Match() { reporter.begin({"0.16", {}, {}, {}}); }
    void step() {
        host.update(now);
        reporter.measure(host, now);
        now += 0.05;
    }
    // The guest is not running.
    void alone(double seconds) {
        for (const double end = now + seconds; now < end;) step();
    }
    void together(double seconds) {
        for (const double end = now + seconds; now < end;) {
            guest.set_local_state(net::HeroNetState());
            guest.update(now);
            step();
        }
    }
    re::match::Record record() const {
        re::match::Record r;
        check(reporter.record(host, &r), "a game with a guest has a record");
        return r;
    }
};

}  // namespace

SACRED_TEST(net_match_report) {
    {
        Match m;
        m.alone(120);
        re::match::Record r;
        check(!m.reporter.record(m.host, &r), "nobody joined: nothing to report");
    }
    {
        Match m;
        m.alone(60);
        m.together(180);
        const re::match::Record r = m.record();
        check(r.game == "sacred" && r.version == "0.16" && r.mode == "underworld" && r.players == 2, "the game");
        check(r.duration_seconds >= 178 && r.duration_seconds <= 181,
              "only the time with a guest: " + std::to_string(r.duration_seconds));
        check(r.ping_ms > 0 && r.ping_ms <= 100 && r.ping95_ms >= r.ping_ms && r.lost_percent == 0,
              "ping " + std::to_string(r.ping_ms) + " ms, lost " + std::to_string(r.lost_percent) + " %");
        check(r.ending == Ending::HostLeft, "the guest is still there: the host left");
        const std::vector<uint8_t> packet = re::match::encode(r);
        re::match::Record sent;
        check(re::match::decode(packet.data(), packet.size(), &sent) && sent.duration_seconds == 180,
              "the lobby server can read it");

        m.guest.disconnect(m.now);
        m.alone(30);
        const re::match::Record quit = m.record();
        check(quit.ending == Ending::Finished && quit.players == 2, "the last guest quit: finished");
        check(quit.duration_seconds <= 181, "alone again does not count");
    }
    {
        Match m;
        m.together(30);
        m.guest_end.lose_every(5);
        m.together(300);
        const int lost = m.record().lost_percent;
        check(lost >= 15 && lost <= 21, "every fifth packet lost: " + std::to_string(lost) + " %");
        m.alone(15);
        check(m.record().ending == Ending::ConnectionLost, "the last guest timed out: connection lost");
        check(m.record().lost_percent == lost, "the packets of a guest who left still count");
    }
    {
        Match m;
        m.together(10);
        m.reporter.campaign_finished();
        check(m.record().ending == Ending::Finished, "after the end of the campaign the host does not leave early");
    }
}

// The master server is a socket on this computer.
SACRED_TEST(net_match_report_consent) {
    re::lobby::UdpSocket master;
    check(master.open(0x7f000001u, 0, nullptr), "a socket for the master server");
    net::NetAddress to;
    to.ip = 0x7f000001u;
    to.port = master.local_port();
    uint32_t ip = 0;
    uint16_t port = 0;
    std::vector<uint8_t> in;

    const auto send_as = [&to](re::match::When when) {
        Match m;
        m.reporter.begin({"0.16", when, to, {}});
        m.together(60);
        return m.reporter.send(m.host, m.now);
    };
    check(!send_as({false, false}), "without the tick nothing is sent");
    check(!send_as({true, true}), "an unattended run sends nothing");
    check(!master.receive(&ip, &port, &in, 100), "no packet arrived");

    Match m;
    m.reporter.begin({"0.16", {true, false}, to, {}});
    m.together(60);
    check(m.reporter.send(m.host, m.now), "with the tick the host sends");
    check(master.receive(&ip, &port, &in, 1000), "the report arrived");
    re::match::Record r;
    check(re::match::decode(in.data(), in.size(), &r) && r.game == "sacred" && r.players == 2 &&
              r.duration_seconds == 60 && r.ping_ms > 0 && r.ending == Ending::HostLeft,
          "the host left early, one minute with one guest");
    const std::vector<uint8_t> answer = re::match::answer();
    master.send(ip, port, answer);
    for (int i = 0; i < 100 && !m.reporter.done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        m.reporter.pump(m.now);
    }
    m.reporter.pump(m.now + 60);
    check(m.reporter.done() && !master.receive(&ip, &port, &in, 100), "answered: exactly one report");

    m.reporter.begin({"0.16", {true, false}, to, {}});
    check(!m.reporter.send(m.host, m.now), "a new session starts from nothing");
}
