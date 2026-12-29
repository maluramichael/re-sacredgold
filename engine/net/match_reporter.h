#pragma once
// The anonymous match report of a network game (docs/module-net.md "Match report"): the host measures while it runs and
// sends one record to the master server when it ends, never without the consent of the player.
#include <string>
#include <vector>

#include "net/udp_socket.h"
#include "re/match_sender.h"

namespace sacred::net {

class NetHost;

// Whether and where a report goes, fixed at the start of a session.
struct ReportSetup {
    std::string version;  // of the game
    re::match::When when;
    NetAddress master;
    re::match::Sender::Log log;
};

class MatchReporter {
public:
    // A new session. A report still on its way goes on.
    void begin(ReportSetup setup);
    // Every frame after NetHost::update.
    void measure(const NetHost& host, double now);
    // The host has seen the end of the campaign: leaving now is no early end.
    void campaign_finished() { finished_ = true; }
    // The game so far, to be taken before NetHost::close. false: nobody ever joined, there is nothing to report.
    bool record(const NetHost& host, re::match::Record* out) const;
    // Once at the end of the session, before NetHost::close. false: nothing goes out.
    bool send(const NetHost& host, double now);
    // Every frame, also after the session: waits for the answer of the master server.
    void pump(double now) { sender_.pump(now); }
    bool done() const { return sender_.done(); }

private:
    re::match::Ending ending(const NetHost& host) const;

    ReportSetup setup_;
    re::match::Sender sender_;
    int most_players_ = 1;      // at once, with the host
    double seconds_ = 0;        // with at least one other player
    double last_update_ = -1;   // < 0: nobody else was there
    double next_sample_ = 0;    // of the round trips
    std::vector<int> ping_ms_;  // every few seconds one of each player
    bool finished_ = false;
};

}  // namespace sacred::net
