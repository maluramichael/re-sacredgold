// What the host measures for the anonymous match report (net/match_meter.h).
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "net/match_meter.h"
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

// A host with its meter and one player, 20 frames a second.
struct Match {
    Wire wire;
    End host_end{wire, 1};
    LossyEnd guest_end{wire, 2};
    net::NetHost host{host_end, session(), net::NetIdentity(), 7};
    net::NetClient guest{guest_end, host_end.local_address(), net::NetIdentity(), 8};
    net::MatchMeter meter;
    double now = 0;

    static net::SessionSettings session() {
        net::SessionSettings s;
        s.underworld = true;
        return s;
    }
    void step() {
        host.update(now);
        meter.update(host, now);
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
        check(meter.record(host, "0.16", &r), "a game with a guest has a record");
        return r;
    }
};

}  // namespace

SACRED_TEST(net_match_report) {
    {
        Match m;
        m.alone(120);
        re::match::Record r;
        check(!m.meter.record(m.host, "0.16", &r), "nobody joined: nothing to report");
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
        m.meter.campaign_finished();
        check(m.record().ending == Ending::Finished, "after the end of the campaign the host does not leave early");
    }
}
