#include "net/match_meter.h"

#include <algorithm>
#include <cmath>

#include "net/peers.h"

namespace sacred::net {
namespace {

constexpr double kSampleEvery = 5.0;  // seconds: ten hours with 15 players stay below 500 KB

}  // namespace

void MatchMeter::update(const NetHost& host, double now) {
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

re::match::Ending MatchMeter::ending(const NetHost& host) const {
    if (finished_) return re::match::Ending::Finished;
    if (!host.players().empty()) return re::match::Ending::HostLeft;
    return host.last_leave() == LeaveReason::Timeout ? re::match::Ending::ConnectionLost : re::match::Ending::Finished;
}

bool MatchMeter::record(const NetHost& host, const std::string& version, re::match::Record* out) const {
    if (most_players_ < 2) return false;
    re::match::Record r;
    r.game = "sacred";
    r.version = version;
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

}  // namespace sacred::net
