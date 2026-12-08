#pragma once
// Gemeinsame Kreaturen im Mehrspieler mit dem Host als Autorität (docs/module-net.md "Gemeinsame Kreaturen"). Der
// Host simuliert die Kreaturen allein und schickt jedem Spieler die feindlichen um dessen Helden: einmal ihre Art
// (zuverlässig), dann zehnmal je Sekunde Lage und Kampfzustand. Der Spieler entfernt seine eigenen feindlichen
// Kreaturen und führt Abbilder (Creature::remote); seine Schläge schickt er mit seinen Kampfwerten an den Host, der
// sie rechnet. Wer später beitritt oder neu lädt, meldet eine neue Epoche und bekommt alles neu. Friedliche
// Figuren, Gegenstände, Dialoge und Quests bleiben je Rechner eigen. Ohne Windows-Header und ohne Renderer, damit
// tests/test_net_world.cpp Host und Spieler in einem Prozess fährt.
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/session.h"
#include "net/peers.h"
#include "rules/character.h"
#include "rules/combat.h"

namespace sacred::coop {

// Kampfwerte und Schlag eines Spielers auf der Leitung.
void write_strike(net::PacketWriter& w, const rules::CombatBlock& b, const rules::StrikeContext& c);
bool read_strike(net::PacketReader& r, rules::CombatBlock* b, rules::StrikeContext* c);

class HostWorld {
public:
    HostWorld(net::NetHost& host, game::GameSession& s) : host_(host), s_(s) {}
    // Je Bild nach GameSession::update.
    void frame(double now);

private:
    struct Member {
        uint32_t epoch = 0;
        double x = 0, y = 0;
        std::set<uint32_t> known;  // Kreaturen, deren Art er kennt
    };
    void receive();
    void send(uint8_t player, Member& m);

    net::NetHost& host_;
    game::GameSession& s_;
    std::map<uint8_t, Member> members_;
    double last_send_ = -1e9;
};

class ClientWorld {
public:
    // Nach dem Laden der Sitzung (combat() vorhanden).
    ClientWorld(net::NetClient& client, game::GameSession& s);
    // Je Bild nach GameSession::update.
    void frame(double now, double dt);
    // Die Abbilder an die eigene Engine zurückgeben (Sitzung beendet). Vor dem Ende der GameSession.
    void detach();
    // Kennung der eigenen Kreatur zu einer des Hosts, 0 ohne.
    uint32_t local_of(uint32_t host_id) const;
    size_t mirrors() const { return mirrors_.size(); }

private:
    struct Mirror {
        uint32_t local = 0;
        int32_t type = -1;
        std::vector<int32_t> equipment;
        std::string name;
        net::StateBuffer path;
        bool has_state = false, alive = false;
        int health = 0;
    };
    void receive(double now);
    void apply(net::PacketReader& r, double now);
    void remove_all();

    net::NetClient& client_;
    game::GameSession& s_;
    std::map<uint32_t, Mirror> mirrors_;  // Kennung beim Host
    uint32_t epoch_ = 0;
    bool lost_ = false;
    double last_ready_ = -1e9;
};

}  // namespace sacred::coop
