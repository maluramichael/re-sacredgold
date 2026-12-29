#include "net/match_reporter.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "net/peers.h"

namespace sacred::net {
namespace {

constexpr double kSampleEvery = 5.0;  // seconds: ten hours with 15 players stay below 500 KB

}  // namespace

void MatchReporter::begin(ReportSetup setup) {
    setup_ = std::move(setup);
    most_players_ = 1;
    seconds_ = next_sample_ = 0;
    last_update_ = -1;
    ping_ms_.clear();
    finished_ = false;
}

void MatchReporter::measure(const NetHost& host, double now) {
    if (last_update_ >= 0) seconds_ += now - last_update_;
    last_update_ = host.players().empty() ? -1 : now;
    most_players_ = (std::max)(most_players_, host.player_count());
    if (now < next_sample_) return;
    for (const RemotePlayer& p : host.players()) {
        if (p.rtt < 0) continue;  // not measured yet
        ping_ms_.push_back(int(std::lround(p.rtt * 1000)));
        next_sample_ = now + kSampleEvery;
    }
}

re::match::Ending MatchReporter::ending(const NetHost& host) const {
    if (finished_) return re::match::Ending::Finished;
    if (!host.players().empty()) return re::match::Ending::HostLeft;
    return host.last_leave() == LeaveReason::Timeout ? re::match::Ending::ConnectionLost : re::match::Ending::Finished;
}

bool MatchReporter::record(const NetHost& host, re::match::Record* out) const {
    if (most_players_ < 2) return false;
    re::match::Record r;
    r.game = "sacred";
    r.version = setup_.version;
    r.mode = host.session().underworld ? "underworld" : "ancaria";
    r.players = most_players_;
    r.duration_seconds = int(seconds_);
    re::match::set_ping(r, ping_ms_);
    const PacketLoss loss = host.packet_loss();
    if (loss.expected > loss.arrived)
        r.lost_percent = int(std::lround(100.0 * double(loss.expected - loss.arrived) / double(loss.expected)));
    r.ending = ending(host);
    *out = r;
    return true;
}

bool MatchReporter::send(const NetHost& host, double now) {
    re::match::Record r;
    return record(host, &r) && sender_.start(r, setup_.when, setup_.master.ip, setup_.master.port, now, setup_.log);
}

}  // namespace sacred::net
