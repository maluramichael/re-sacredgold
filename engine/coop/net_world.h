#pragma once
// Gemeinsame Welt im Mehrspieler mit dem Host als Autorität (docs/module-net.md "Gemeinsame Kreaturen", "Kreaturen
// greifen Spieler an", "Beute", "Erfahrung in der Gruppe"). Der Host simuliert die Kreaturen allein und schickt jedem
// Spieler die feindlichen um dessen Helden: einmal ihre Art (zuverlässig), dann zehnmal je Sekunde Lage und
// Kampfzustand. Der Spieler entfernt seine eigenen feindlichen Kreaturen und führt Abbilder (Creature::remote); seine
// Schläge schickt er mit seinen Kampfwerten an den Host, der sie prüft und rechnet. Der Host kennt auch die Helden der
// Spieler (Kampfwerte, Leben, Lage): Kreaturen greifen sie an, die Treffer rechnet der Host und schickt sie dem
// Spieler, Beute liegt für alle auf dem Boden (der Host entscheidet beim Aufheben), die Erfahrung einer Tötung teilt
// der Host unter allen nahen Helden. Der Host hält die Sektoren um jeden Helden geladen. Wer später beitritt oder neu
// lädt, meldet eine neue Epoche und bekommt alles neu. Friedliche Figuren, Dialoge und Quests bleiben je Rechner eigen.
// Ohne Windows-Header und ohne Renderer, damit tests/test_net_world.cpp Host und Spieler in einem Prozess fährt.
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/session.h"
#include "net/peers.h"
#include "rules/character.h"
#include "rules/combat.h"

namespace sacred::interact {
class Interaction;
struct LootItem;
}  // namespace sacred::interact

namespace sacred::coop {

// Kampfwerte und Schlag eines Spielers auf der Leitung.
void write_strike(net::PacketWriter& w, const rules::CombatBlock& b, const rules::StrikeContext& c);
bool read_strike(net::PacketReader& r, rules::CombatBlock* b, rules::StrikeContext* c);
// Die Kampfwerte des Helden mit allem, was der Host zum Verteidigen und für Beute und Erfahrung braucht.
void write_hero_block(net::PacketWriter& w, const rules::CombatBlock& b);
bool read_hero_block(net::PacketReader& r, rules::CombatBlock* b);

// Grenzen für Werte, die ein Spieler schickt (eigene Festlegung, großzügig, nicht aus den Daten abgeleitet): was
// darüber liegt, glaubt der Host nicht. Kampfwerte und Schlag.
bool plausible_block(const rules::CombatBlock& b);
bool plausible_strike(const rules::StrikeContext& c);

class HostWorld {
public:
    HostWorld(net::NetHost& host, game::GameSession& s);
    ~HostWorld();
    HostWorld(const HostWorld&) = delete;
    HostWorld& operator=(const HostWorld&) = delete;
    // Beute auf dem Boden teilen (ohne Aufruf: nur Kreaturen und Kampf).
    void set_interaction(interact::Interaction* in) { loot_ = in; }
    // Je Bild nach GameSession::update (und Interaction::update).
    void frame(double now);

    // Zähler für Tests und Log.
    struct Stats {
        uint64_t strikes = 0, strikes_refused = 0;    // Schläge, angenommen und verworfen
        uint64_t effects = 0, effects_refused = 0;    // Wirkungen von Kampfkünsten
        uint64_t blocks = 0, blocks_refused = 0;      // gemeldete Kampfwerte
        uint64_t claims = 0, claims_refused = 0;      // Ansprüche auf Beute
        uint64_t hits_sent = 0, experience_sent = 0;  // Treffer und Erfahrung an Spieler
    };
    const Stats& stats() const { return stats_; }
    // Sektoren, die der Host für die Helden der Spieler lädt (Zahl der geladenen Nachbarn für Tests).
    size_t extra_sectors() const { return extra_sectors_; }

private:
    // Eimer für Schläge, Wirkungen und Ansprüche: capacity auf einmal, rate je Sekunde nach.
    struct Bucket {
        double capacity = 10, rate = 5, tokens = 10, last = -1;
        bool take(double now);
    };
    struct Member {
        uint32_t epoch = 0;
        double x = 0, y = 0;
        int floor = 0;
        std::set<uint32_t> known;       // Kreaturen, deren Art er kennt
        std::set<uint32_t> loot_known;  // Gegenstände, die bei ihm liegen
        game::Combat::RemoteHero hero;
        bool block_dirty = false;
        // Schläge und Wirkungen zählen je Spieler (Eimer groß genug für einen Flächenzauber über ein Rudel) und je
        // Kreatur (ein Ziel allein bekommt nicht mehr, als ein ehrlicher Spieler schafft).
        Bucket strikes{40, 30, 40, -1}, effects{20, 15, 20, -1}, claims{16, 4, 16, -1};
        std::map<uint32_t, Bucket> strike_at, effect_at;
        double loot_sent = -1e9;
    };
    void receive(double now);
    void send(uint8_t player, Member& m);
    void send_loot(uint8_t player, Member& m);
    void update_heroes(double now);
    void on_pickup(uint8_t player, Member& m, uint32_t id, double now);
    // Nimmt je eine Marke aus dem Eimer der Kreatur und dem des Spielers; alte Eimer räumt prune weg.
    static bool allow(Bucket& total, std::map<uint32_t, Bucket>& at, uint32_t creature, double cap, double rate,
                      double now);
    void prune(double now);

    net::NetHost& host_;
    game::GameSession& s_;
    interact::Interaction* loot_ = nullptr;
    std::map<uint8_t, Member> members_;
    double last_send_ = -1e9, last_prune_ = 0;
    size_t extra_sectors_ = 0;
    Stats stats_;
};

class ClientWorld {
public:
    // Nach dem Laden der Sitzung (combat() vorhanden).
    ClientWorld(net::NetClient& client, game::GameSession& s);
    // Beute des Hosts auf dem Boden zeigen und Ansprüche an ihn schicken.
    void set_interaction(interact::Interaction* in);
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
    void send_hero(double now);

    net::NetClient& client_;
    game::GameSession& s_;
    interact::Interaction* loot_ = nullptr;
    std::map<uint32_t, Mirror> mirrors_;  // Kennung beim Host
    uint32_t epoch_ = 0;
    bool lost_ = false;
    double last_ready_ = -1e9, last_vitals_ = -1e9, last_block_check_ = -1e9, last_block_sent_ = -1e9;
    std::vector<uint8_t> block_bytes_;
};

}  // namespace sacred::coop
