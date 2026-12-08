// Gemeinsame Kreaturen im Mehrspieler (coop/net_world.h, docs/module-net.md): Host und Spieler mit je eigener
// Spielsitzung in einem Prozess über eine Verbindung im Speicher. Der Spieler sieht die Kreaturen des Hosts und
// keine eigenen feindlichen, seine Schläge rechnet der Host, der Tod gilt bei beiden, wer später kommt, sieht den
// Gefallenen schon liegen.
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "coop/net_world.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "net/peers.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 30.0;

struct Wire {
    std::map<net::NetAddress, std::deque<net::Datagram>> inbox;
};

class End : public net::DatagramTransport {
public:
    End(Wire& w, uint16_t port) : w_(w) {
        addr_.ip = 0x7f000001u;
        addr_.port = port;
    }
    bool send(const net::NetAddress& to, const uint8_t* d, size_t n) override {
        net::Datagram g;
        g.addr = addr_;
        g.data.assign(d, d + n);
        w_.inbox[to].push_back(std::move(g));
        return true;
    }
    bool receive(net::Datagram* out) override {
        std::deque<net::Datagram>& q = w_.inbox[addr_];
        if (q.empty()) return false;
        *out = std::move(q.front());
        q.pop_front();
        return true;
    }
    net::NetAddress local_address() const override { return addr_; }

private:
    Wire& w_;
    net::NetAddress addr_;
};

std::unique_ptr<game::GameSession> open_session(const Vfs& vfs, uint32_t seed) {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = seed;
    auto s = std::make_unique<game::GameSession>(vfs, cfg);
    s->load_all();
    s->game().place_hero(game::CellPos{3237, 2527, 0});
    return s;
}

uint32_t spawn(game::GameSession& s, int32_t type, int cells) {
    const game::Hero& h = s.game().hero();
    for (int r = cells; r < cells + 6; ++r)
        for (int k = 0; k < 4; ++k) {
            const int cx = h.cell_x() + (k == 0 ? r : k == 2 ? -r : 0);
            const int cy = h.cell_y() + (k == 1 ? r : k == 3 ? -r : 0);
            if (!s.terrain().walkable(cx, cy, 0)) continue;
            game::Creature c;
            c.type = type;
            c.hostile = true;
            c.flags = 1;
            c.flags_set = true;
            c.origin = game::Origin::Script;
            c.x = c.home_x = game::cell_center_units(cx);
            c.y = c.home_y = game::cell_center_units(cy);
            return s.population().add_creature(c).id;
        }
    return 0;
}

const game::Creature* creature(game::GameSession& s, uint32_t id) {
    for (const game::Creature& c : s.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

bool down(game::GameSession& s, uint32_t id) {
    const game::CreatureFight* f = s.combat().fight(id);
    return f && (f->phase == game::CreatureFight::Phase::Dying || f->phase == game::CreatureFight::Phase::Dead);
}

}  // namespace

SACRED_TEST(net_world_strike_wire) {
    rules::CombatBlock b;
    b.level = 12;
    b.attributes[2] = 77;
    b.damage_max[1] = 31.5f;
    b.attack = 120;
    b.skills.push_back({24, 3});
    rules::StrikeContext c;
    c.spell = true;
    c.fixed_damage[2] = 9;
    net::PacketWriter w;
    coop::write_strike(w, b, c);
    check(w.size() < 400, "ein Schlag passt in ein Datagramm");
    rules::CombatBlock b2;
    rules::StrikeContext c2;
    net::PacketReader r(w.data());
    check(coop::read_strike(r, &b2, &c2), "lesbar");
    check(b2.level == 12 && b2.attributes[2] == 77 && b2.damage_max[1] == 31.5f && b2.attack == 120 &&
              b2.skills.size() == 1 && b2.skills[0].level == 3 && c2.spell && c2.fixed_damage[2] == 9,
          "alle Werte kommen an");
    net::PacketReader cut(w.data().data(), w.size() - 1);
    check(!coop::read_strike(cut, &b2, &c2), "abgeschnitten wird verworfen");
}

SACRED_TEST_DATA(net_world_shared_kill) {
    Vfs vfs(game_dir, "");
    auto hs = open_session(vfs, 7);
    auto cs = open_session(vfs, 99);
    Wire wire;
    End host_end(wire, 1000), client_end(wire, 2000);
    net::NetIdentity me;
    net::NetHost host(host_end, net::SessionSettings(), me, 1);
    net::NetClient client(client_end, host_end.local_address(), me, 2);

    // Vor dem Beitritt: eine Kreatur beim Host, eine schon gefallen.
    const uint32_t foe = spawn(*hs, 5, 3);
    const uint32_t corpse = spawn(*hs, 5, 5);
    check(foe && corpse, "Kreaturen beim Host");
    hs->combat().script_health(corpse, 0);

    coop::HostWorld hw(host, *hs);
    std::unique_ptr<coop::ClientWorld> cw;
    double now = 0;
    const auto step = [&] {
        now += kDt;
        host.update(now);
        client.update(now);
        hs->update(kDt);
        cs->update(kDt);
        hw.frame(now);
        if (!cw && client.connected()) cw = std::make_unique<coop::ClientWorld>(client, *cs);
        if (cw) cw->frame(now, kDt);
    };
    for (int i = 0; i < 45; ++i) step();
    check(client.connected() && cw, "verbunden");
    const uint32_t local = cw->local_of(foe);
    check(local != 0 && creature(*cs, local), "der Spieler hat das Abbild");
    check(cw->local_of(corpse) != 0 && down(*cs, cw->local_of(corpse)), "wer später kommt, sieht den Gefallenen");
    const game::Creature* a = creature(*hs, foe);
    const game::Creature* b = creature(*cs, local);
    check(a && b && a->type == b->type && std::hypot(a->x - b->x, a->y - b->y) < 120, "gleiche Art, gleicher Ort");
    int own = 0;
    for (const game::Creature& c : cs->population().creatures())
        if (!c.gone && !c.remote && (c.hostile || (c.flags & 1u) != 0)) ++own;
    check(own == 0, "keine eigenen feindlichen Kreaturen beim Spieler");

    // Der Spieler greift an; gerechnet wird beim Host.
    const uint64_t kills = hs->combat().stats().kills;
    const uint32_t xp = cs->character().experience();
    cs->combat().set_cheat_kill(true);
    check(cs->combat().attack_until_dead(local), "Angriff auf das Abbild");
    for (int i = 0; i < 450 && !down(*cs, local); ++i) step();
    check(down(*hs, foe), "beim Host gefallen");
    check(down(*cs, local), "beim Spieler gefallen");
    check(hs->combat().stats().kills == kills + 1 && cs->combat().stats().kills == 0, "den Tod rechnet nur der Host");
    check(cs->character().experience() > xp, "der Spieler bekommt Erfahrung");

    // Entfernt der Host die Kreatur, geht auch das Abbild.
    for (game::Creature& c : hs->population().creatures())
        if (c.id == foe) c.gone = true;
    for (int i = 0; i < 15; ++i) step();
    check(cw->local_of(foe) == 0 && !creature(*cs, local), "Abbild entfernt");

    cw->detach();
    client.disconnect(now);
    host.close(now);
}
