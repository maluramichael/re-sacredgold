#pragma once
// What the host measures during a network game for the anonymous match report (anvil re/match_report.h,
// docs/module-net.md "Match report"). It only measures: whether anything is sent decides app/net_play.cpp, and never
// without the consent of the player.
#include <string>
#include <vector>

#include "re/match_report.h"

namespace sacred::net {

class NetHost;

class MatchMeter {
public:
    // Every frame after NetHost::update.
    void update(const NetHost& host, double now);
    // The host has seen the end of the campaign: leaving now is no early end.
    void campaign_finished() { finished_ = true; }
    // The game so far, to be taken before NetHost::close. false: nobody ever joined, there is nothing to report.
    bool record(const NetHost& host, const std::string& version, re::match::Record* out) const;

private:
    re::match::Ending ending(const NetHost& host) const;

    int most_players_ = 1;      // at once, with the host
    double seconds_ = 0;        // with at least one other player
    double last_update_ = -1;   // < 0: nobody else was there
    double next_sample_ = 0;    // of the round trips
    std::vector<int> ping_ms_;  // every few seconds one of each player
    bool finished_ = false;
};

}  // namespace sacred::net
