// Gemeinsame Welt im Mehrspieler (coop/net_world.h, docs/module-net.md): Host und Spieler mit je eigener Spielsitzung
// in einem Prozess über eine Verbindung im Speicher. Der Spieler sieht die Kreaturen des Hosts und keine eigenen
// feindlichen, seine Schläge rechnet der Host, der Tod gilt bei beiden, wer später kommt, sieht den Gefallenen schon
// liegen. Kreaturen greifen auch den Spieler an (der Host rechnet den Treffer), Beute und Erfahrung gehören allen, der
// Host hält die Sektoren um jeden Helden, und er glaubt dem Spieler nur, was in Grenzen liegt.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "coop/net_world.h"
#include "coop/remote_forms.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "net/peers.h"
#include "net_memory.h"
#include "rules/party.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 30.0;

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

std::unique_ptr<game::GameSession> open_session(const Vfs& vfs, uint32_t seed,
                                                std::unique_ptr<interact::Interaction>* in = nullptr) {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = seed;
    auto s = std::make_unique<game::GameSession>(vfs, cfg);
    if (in) *in = std::make_unique<interact::Interaction>(*s);  // vor dem Laden (interaction.h)
    s->load_all();
    s->game().place_hero(game::CellPos{3237, 2527, 0});
    return s;
}

// Eine feindliche Kreatur auf einer begehbaren Zelle im Ring zwischen cells und cells + 5 Zellen um (cx, cy).
uint32_t spawn_at(game::GameSession& s, int32_t type, int cx0, int cy0, int cells) {
    for (int r = cells; r < cells + 6; ++r)
        for (int k = 0; k < 4; ++k) {
            const int cx = cx0 + (k == 0 ? r : k == 2 ? -r : 0);
            const int cy = cy0 + (k == 1 ? r : k == 3 ? -r : 0);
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

uint32_t spawn(game::GameSession& s, int32_t type, int cells) {
    const game::Hero& h = s.game().hero();
    return spawn_at(s, type, h.cell_x(), h.cell_y(), cells);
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

// Eine begehbare Zelle bei (cx, cy) oder in der Nähe auf Ebene 0.
bool walkable_near(game::GameSession& s, int* cx, int* cy) {
    for (int d = 0; d < 12; ++d)
        for (int dy = -d; dy <= d; ++dy)
            for (int dx = -d; dx <= d; ++dx)
                if (std::abs(dx) == d || std::abs(dy) == d) {
                    s.store().get((*cx + dx) >> 6, (*cy + dy) >> 6);  // der Sektor muss geladen sein
                    if (s.terrain().walkable(*cx + dx, *cy + dy, 0)) {
                        *cx += dx;
                        *cy += dy;
                        return true;
                    }
                }
    return false;
}

// Host und Spieler mit je eigener Sitzung, die Lagen beider Helden gehen je Schritt über das Netz.
struct Pair {
    Wire wire;
    End host_end{wire, 1000}, client_end{wire, 2000};
    net::NetIdentity me;
    std::unique_ptr<game::GameSession> hs, cs;
    std::unique_ptr<interact::Interaction> hi, ci;  // nach den Sitzungen: sie gehen vor ihnen
    std::unique_ptr<net::NetHost> host;
    std::unique_ptr<net::NetClient> client;
    std::unique_ptr<coop::HostWorld> hw;
    std::unique_ptr<coop::ClientWorld> cw;
    double now = 0;

    Pair(const Vfs& vfs, bool with_loot = false) {
        hs = open_session(vfs, 7, with_loot ? &hi : nullptr);
        cs = open_session(vfs, 99, with_loot ? &ci : nullptr);
        host = std::make_unique<net::NetHost>(host_end, net::SessionSettings(), me, 1);
        client = std::make_unique<net::NetClient>(client_end, host_end.local_address(), me, 2);
        hw = std::make_unique<coop::HostWorld>(*host, *hs);
        if (hi) hw->set_interaction(hi.get());
    }
    ~Pair() {
        if (cw) cw->detach();
        cw.reset();
        hw.reset();
        client->disconnect(now);
        host->close(now);
    }
    void step() {
        now += kDt;
        host->set_local_state(coop::hero_state(*hs));
        client->set_local_state(coop::hero_state(*cs));
        host->update(now);
        client->update(now);
        hs->update(kDt);
        cs->update(kDt);
        if (hi) hi->update(kDt);
        if (ci) ci->update(kDt);
        hw->frame(now);
        if (!cw && client->connected()) {
            cw = std::make_unique<coop::ClientWorld>(*client, *cs);
            if (ci) cw->set_interaction(ci.get());
        }
        if (cw) cw->frame(now, kDt);
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i) step();
    }
    // Die Fenster des Spielstarts (Tipps, Dialoge) zu: solange eines offen ist, handelt der Held auf keinen Klick.
    void close_windows() {
        for (int k = 0; k < 8; ++k) {
            const bool h = hi && hi->window_open(), c = ci && ci->window_open();
            if (!h && !c) return;
            if (h) hi->choose(0);
            if (c) ci->choose(0);
            steps(3);
        }
    }
    // Schritte, bis die Bedingung gilt (höchstens n); true, wenn sie galt.
    template <typename F>
    bool until(int n, F cond) {
        for (int i = 0; i < n; ++i) {
            if (cond()) return true;
            step();
        }
        return cond();
    }
    uint8_t player() const { return client->local_id(); }
};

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

SACRED_TEST(net_world_block_wire_and_limits) {
    rules::CombatBlock b;
    b.level = 40;
    b.attributes[1] = 120;
    b.damage_min[0] = 20;
    b.damage_max[0] = 55;
    b.resistance[1] = 30;
    b.attack = 800;
    b.defense = 900;
    b.max_health = 2400;
    b.luck = 12;
    b.experience_percent = 5;
    b.experience_factor = 1.1f;
    b.damping[3] = 9;
    b.skills.push_back({10, 4});
    net::PacketWriter w;
    coop::write_hero_block(w, b);
    check(w.size() < 600, fmt("die Kampfwerte passen in ein Datagramm (%u Byte)", unsigned(w.size())));
    rules::CombatBlock b2;
    net::PacketReader r(w.data());
    check(coop::read_hero_block(r, &b2) && b2.level == 40 && b2.max_health == 2400 && b2.luck == 12 &&
              b2.damping[3] == 9 && b2.resistance[1] == 30 && b2.experience_factor == 1.1f,
          "Kampfwerte mit Verteidigung und Boni kommen an");
    check(coop::plausible_block(b), "vernünftige Werte gelten");

    rules::CombatBlock bad = b;
    bad.level = 0;
    check(!coop::plausible_block(bad), "Stufe 0 gilt nicht");
    bad = b;
    bad.level = 400;
    check(!coop::plausible_block(bad), "Stufe 400 gilt nicht");
    bad = b;
    bad.damage_max[2] = 1e9f;
    check(!coop::plausible_block(bad), "Schaden über jedem Maß gilt nicht");
    bad = b;
    bad.damage_min[0] = 80;
    check(!coop::plausible_block(bad), "kleinster Schaden über dem größten gilt nicht");
    bad = b;
    bad.attack = std::nanf("");
    check(!coop::plausible_block(bad), "keine Zahl gilt nicht");
    bad = b;
    bad.skills.assign(65, rules::SkillSlot{});
    check(!coop::plausible_block(bad), "zu viele Fertigkeiten gelten nicht");
    bad = b;
    bad.experience_factor = 50;
    check(!coop::plausible_block(bad), "Erfahrungsfaktor 50 gilt nicht");
    net::PacketWriter w2;
    coop::write_hero_block(w2, bad);
    net::PacketReader r2(w2.data());
    check(!coop::read_hero_block(r2, &b2), "beim Lesen wird dasselbe geprüft");

    rules::StrikeContext c;
    check(coop::plausible_strike(c), "ein gewöhnlicher Schlag gilt");
    c.fixed_damage[0] = 65534;
    check(coop::plausible_strike(c), "ein stärkster Zauber gilt");
    c.fixed_damage[0] = 70000;
    check(!coop::plausible_strike(c), "mehr als jeder Zauber gilt nicht");
    c = rules::StrikeContext();
    c.event_factor = 99;
    check(!coop::plausible_strike(c), "Faktor 99 gilt nicht");
}

SACRED_TEST_DATA(net_world_party_split) {
    Vfs vfs(game_dir, "");
    auto s = open_session(vfs, 5);
    const rules::Balance& b = s->combat().balance();
    const float bonus = b.f(rules::bal::Teambonus);
    check(bonus > 0.0f && bonus < 10.0f, fmt("Teambonus aus Balance.bin gelesen: %.4f", double(bonus)));
    check(rules::party_pool(b, 1000, 1) == 1000, "ein Mitglied: der Topf bleibt");
    const uint32_t two = rules::party_pool(b, 1000, 2);
    check(two == uint32_t(1000.0 * double(bonus)), fmt("zwei Mitglieder: Topf mal Teambonus (%u)", two));
    float cap = 1.0f;
    for (int i = 0; i < 3; ++i) cap *= bonus;
    check(rules::party_pool(b, 1000, 9) == uint32_t(1000.0 * double(cap)),
          "ab vier Mitgliedern wächst der Topf nicht mehr");
    check(rules::party_pool(b, 1000, 4) == rules::party_pool(b, 1000, 16),
          "vier und sechzehn Mitglieder: gleicher Topf");

    const std::vector<uint32_t> equal = rules::party_shares(1000, {10, 10});
    check(equal.size() == 2 && equal[0] == 500 && equal[1] == 500, "gleiche Stufen teilen gleich");
    const std::vector<uint32_t> uneven = rules::party_shares(10000, {1, 9});
    // (1 + 9)^2 = 100 und (9 + 9)^2 = 324.
    check(uneven.size() == 2 && uneven[0] == uint32_t(10000.0 * 100.0 / 424.0) &&
              uneven[1] == uint32_t(10000.0 * 324.0 / 424.0),
          fmt("Anteile nach (L + 9)^2: %u und %u", uneven[0], uneven[1]));
    check(rules::party_shares(777, {20})[0] == 777, "ein Mitglied bekommt alles");
    check(rules::party_shares(100, {0, 0})[0] == 50, "Stufe 0 zählt als 1");
    const std::vector<uint32_t> tiny = rules::party_shares(1, {1, 1, 1});
    check(tiny[0] == 1 && tiny[1] == 1 && tiny[2] == 1, "jedes Mitglied bekommt mindestens 1");
}

SACRED_TEST_DATA(net_world_shared_kill) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);

    // Vor dem Beitritt: eine Kreatur beim Host, eine schon gefallen.
    const uint32_t foe = spawn(*p.hs, 5, 3);
    const uint32_t corpse = spawn(*p.hs, 5, 5);
    check(foe && corpse, "Kreaturen beim Host");
    p.hs->combat().script_health(corpse, 0);

    p.steps(45);
    check(p.client->connected() && p.cw, "verbunden");
    const uint32_t local = p.cw->local_of(foe);
    check(local != 0 && creature(*p.cs, local), "der Spieler hat das Abbild");
    check(p.cw->local_of(corpse) != 0 && down(*p.cs, p.cw->local_of(corpse)), "wer später kommt, sieht den Gefallenen");
    const game::Creature* a = creature(*p.hs, foe);
    const game::Creature* b = creature(*p.cs, local);
    check(a && b && a->type == b->type && std::hypot(a->x - b->x, a->y - b->y) < 120, "gleiche Art, gleicher Ort");
    int own = 0;
    for (const game::Creature& c : p.cs->population().creatures())
        if (!c.gone && !c.remote && (c.hostile || (c.flags & 1u) != 0)) ++own;
    check(own == 0, "keine eigenen feindlichen Kreaturen beim Spieler");

    // Der Spieler greift an; gerechnet wird beim Host.
    const uint64_t kills = p.hs->combat().stats().kills;
    const uint32_t xp = p.cs->character().experience();
    p.cs->combat().set_cheat_kill(true);
    check(p.cs->combat().attack_until_dead(local), "Angriff auf das Abbild");
    p.until(450, [&] { return down(*p.cs, local); });
    check(down(*p.hs, foe), "beim Host gefallen");
    check(down(*p.cs, local), "beim Spieler gefallen");
    check(p.hs->combat().stats().kills == kills + 1 && p.cs->combat().stats().kills == 0,
          "den Tod rechnet nur der Host");
    p.steps(15);  // die Erfahrung kommt als eigene Nachricht
    check(p.cs->character().experience() > xp, "der Spieler bekommt Erfahrung");

    // Entfernt der Host die Kreatur, geht auch das Abbild.
    for (game::Creature& c : p.hs->population().creatures())
        if (c.id == foe) c.gone = true;
    p.steps(15);
    check(p.cw->local_of(foe) == 0 && !creature(*p.cs, local), "Abbild entfernt");
}

SACRED_TEST_DATA(net_world_creature_attacks_guest) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);
    // Der Spieler steht 25 Zellen (1.340 Einheiten) vom Host-Helden weg: nur er kann das Ziel sein.
    int gx = 3237 + 25, gy = 2527;
    check(walkable_near(*p.cs, &gx, &gy), "Zelle für den Spieler");
    p.cs->game().place_hero(game::CellPos{gx, gy, 0});
    const uint32_t foe = spawn_at(*p.hs, 5, gx, gy, 3);
    check(foe != 0, "Kreatur beim Spieler");
    p.steps(60);
    check(p.client->connected() && p.cw && p.cw->local_of(foe) != 0, "verbunden, Abbild da");
    const game::Combat::RemoteHero* rh = p.hs->combat().remote_hero(p.player());
    check(rh && rh->has_block && rh->block.level == p.cs->character().block().level &&
              std::hypot(rh->x - p.cs->game().hero().x, rh->y - p.cs->game().hero().y) < 120,
          "der Host kennt den Helden des Spielers: Kampfwerte und Lage");
    check(rh && rh->max_health == p.cs->character().max_health(), "und sein Leben");
    check(
        std::hypot(p.hs->game().hero().x - p.cs->game().hero().x, p.hs->game().hero().y - p.cs->game().hero().y) > 1000,
        "der Held des Hosts steht weit weg");

    const int cs_health = p.cs->character().health(), hs_health = p.hs->character().health();
    bool targeted = false;
    const uint32_t me = game::Combat::kRemoteHeroBase + p.player();
    check(p.until(2400,
                  [&] {
                      const game::CreatureFight* f = p.hs->combat().fight(foe);
                      targeted = targeted || (f && f->target == me);
                      return p.cs->character().health() < cs_health;
                  }),
          "die Kreatur greift den Spieler an, sein Leben sinkt");
    check(targeted, "ihr Gegner ist der Held des Spielers");
    check(p.hs->character().health() == hs_health, "der Host-Held bleibt unberührt");
    check(p.hw->stats().hits_sent > 0 && p.hs->combat().stats().creature_hits > 0,
          "den Treffer rechnet der Host und schickt ihn");
    check(p.cs->combat().stats().creature_hits > 0, "der Spieler wendet ihn an");
    const std::vector<game::CombatEvent> ev = p.cs->combat().take_events();
    bool heard = false;
    for (const game::CombatEvent& e : ev) heard = heard || (e.kind == game::CombatEvent::Kind::Hit && e.target == 0);
    check(heard, "Treffer als Ereignis beim Spieler (Zahl, Ton)");

    // Fällt der Held des Spielers, lässt die Kreatur ab.
    p.cs->character().set_health(1);
    check(p.until(1800, [&] { return p.cs->combat().hero_dead(); }), "der Spieler fällt");
    p.steps(20);
    const game::CreatureFight* f = p.hs->combat().fight(foe);
    check(f && f->target != me, "die Kreatur lässt vom Gefallenen ab");
    check(p.hs->combat().remote_hero(p.player()) && p.hs->combat().remote_hero(p.player())->dead,
          "der Host weiß, dass er gefallen ist");
}

// A creature's spell in a network game: the host casts, the guest sees it fly and is held by the stone.
SACRED_TEST_DATA(net_world_creature_spells) {
    const Vfs vfs(game_dir, "");
    Pair p(vfs);
    int gx = 3237 + 25, gy = 2527;
    check(walkable_near(*p.cs, &gx, &gy), "a cell for the guest");
    p.cs->game().place_hero(game::CellPos{gx, gy, 0});
    const uint32_t foe = spawn_at(*p.hs, 5, gx, gy, 6);
    p.steps(60);
    check(p.cw && p.cw->local_of(foe) != 0, "connected, the mirror is there");

    const auto order = [&](int spell) {
        game::Creature* c = nullptr;
        for (game::Creature& o : p.hs->population().creatures())
            if (o.id == foe) c = &o;
        game::CreatureFight* f = p.hs->combat().ensure(foe);
        if (c && f) p.hs->combat().spells().start(*c, *f, spell, {p.cs->game().hero().x, p.cs->game().hero().y});
    };
    order(25);
    check(p.until(300, [&] { return p.cs->combat().spells().hero_held(); }), "the guest's hero is stone");
    check(!p.hs->combat().spells().hero_held(), "the host's hero is not");
    p.steps(200);
    check(!p.cs->combat().spells().hero_held(), "and free again");

    order(5);
    check(p.until(300, [&] { return p.cs->combat().spells().flying() > 0; }), "the guest sees the fireball");
}

// An archer's arrow at the guest: the host rolls it, the guest's copy flies and harms nobody.
SACRED_TEST_DATA(net_world_creature_arrow) {
    const Vfs vfs(game_dir, "");
    Pair p(vfs);
    int gx = 3237 + 25, gy = 2527;
    check(walkable_near(*p.cs, &gx, &gy), "a cell for the guest");
    p.cs->game().place_hero(game::CellPos{gx, gy, 0});
    const uint32_t foe = spawn_at(*p.hs, 313, gx, gy, 7);
    for (game::Creature& c : p.hs->population().creatures())
        if (c.id == foe) c.equipment = {1732};
    p.steps(60);
    check(p.cw && p.cw->local_of(foe) != 0, "connected, the mirror is there");
    const uint32_t mirror = p.cw ? p.cw->local_of(foe) : 0;

    // The copy alone: flies through the guest's hero, who loses nothing by it.
    p.hs->combat().set_hero_hit_hook(nullptr);
    game::Creature* c = nullptr;
    for (game::Creature& o : p.hs->population().creatures())
        if (o.id == foe) c = &o;
    game::CreatureFight* f = p.hs->combat().ensure(foe);
    const game::Hero& guest = p.cs->game().hero();
    const int64_t before = p.cs->combat().stats().damage_taken, host_before = p.hs->combat().stats().damage_taken;
    int seen = 0;
    for (int shot = 0; c && f && shot < 6; ++shot) {
        f->level = 60;  // hits a beginner
        p.hs->combat().spells().start(*c, *f, game::kBowShot, {guest.x, guest.y});
        if (p.until(240, [&] { return p.cs->combat().spells().flying() > 0; })) ++seen;
        p.until(240, [&] { return p.cs->combat().spells().flying() == 0; });
    }
    check(mirror != 0 && seen == 6, "the guest sees the arrows: " + std::to_string(seen));
    check(p.cs->combat().stats().damage_taken == before, "his copies harm him not");
    check(p.hs->combat().stats().damage_taken == host_before, "nor the host's hero");
}

SACRED_TEST_DATA(net_world_far_player_sectors) {
    Vfs vfs(game_dir, "");
    Pair p(vfs, true);
    p.steps(10);
    p.close_windows();
    p.hs->host().take_movies();
    const double hx0 = p.hs->game().hero().x, hy0 = p.hs->game().hero().y;
    // Der Spieler steht drei Sektoren vom Host entfernt; dort sollen Kreaturen leben.
    const int host_sx = 3237 >> 6, host_sy = 2527 >> 6;
    int far_sx = -1, far_sy = -1, gx = 0, gy = 0;
    for (const auto& d : {std::pair<int, int>{3, 0}, {-3, 0}, {0, 3}, {0, -3}, {3, 3}, {-3, -3}}) {
        const int sx = host_sx + d.first, sy = host_sy + d.second;
        if (!p.hs->store().exists(sx, sy)) continue;
        p.cs->store().get(sx, sy);
        int cx = sx * 64 + 32, cy = sy * 64 + 32;
        if (!walkable_near(*p.cs, &cx, &cy)) continue;
        far_sx = sx, far_sy = sy, gx = cx, gy = cy;
        break;
    }
    check(far_sx >= 0, "ein ferner Sektor mit begehbarer Zelle");
    check(!p.hs->sectors().is_active(far_sx, far_sy), "beim Host noch nicht betreten");
    const size_t before = p.hs->population().creatures().size();
    p.cs->game().place_hero(game::CellPos{gx, gy, 0});
    p.steps(120);
    check(p.client->connected(), "verbunden");
    bool all = true;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (p.hs->store().exists(far_sx + dx, far_sy + dy))
                all = all && p.hs->sectors().is_active(far_sx + dx, far_sy + dy);
    check(all, "der Host hat die 3 x 3 Sektoren um den Spieler betreten");
    check(p.hw->extra_sectors() > 0, "und geladen");
    check(p.hs->sectors().is_active(host_sx, host_sy), "die um den eigenen Helden bleiben");
    check(p.hs->population().creatures().size() > before, "ihre Sektorfunktionen haben Kreaturen erzeugt");
    int foes_near = 0, mirrors_near = 0;
    for (const game::Creature& c : p.hs->population().creatures())
        if (!c.gone && (c.hostile || (c.flags & 1u) != 0) &&
            std::hypot(c.x - p.cs->game().hero().x, c.y - p.cs->game().hero().y) < 3000) {
            ++foes_near;
            if (p.cw->local_of(c.id)) ++mirrors_near;
        }
    check(foes_near > 0 && mirrors_near > 0, fmt("der Spieler sieht Feinde dort (%d von %d)", mirrors_near, foes_near));
    // Die Skripte der fernen Sektoren laufen beim Host, dürfen aber seinen Helden und sein Fenster nicht anfassen.
    check(!p.hi->window_open() && p.hs->host().take_movies().empty() && !p.hs->host().focus_creature() &&
              !p.hs->host().cinema(),
          "keine Fenster, Filme oder Kamerafahrten beim Host durch die Sektoren des Spielers");
    check(std::hypot(p.hs->game().hero().x - hx0, p.hs->game().hero().y - hy0) < 1.0,
          "der Held des Hosts steht, wo er stand");

    // Geht der Spieler zurück, räumt der Host die fernen Sektoren wieder.
    p.cs->game().place_hero(game::CellPos{3237, 2527, 0});
    p.steps(120);
    check(!p.hs->sectors().is_active(far_sx, far_sy), "die fernen Sektoren gelten wieder als verlassen");
    check(p.hs->sectors().is_active(host_sx, host_sy), "der eigene Sektor bleibt");
}

SACRED_TEST_DATA(net_world_party_experience) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);
    const uint32_t foe = spawn(*p.hs, 76, 3);  // Goblinkrieger: gibt mehr als einen Punkt
    const uint32_t foe2 = spawn(*p.hs, 76, 5);
    check(foe && foe2, "zwei Kreaturen");
    p.steps(45);
    check(p.cw && p.cw->local_of(foe) && p.cw->local_of(foe2), "Abbilder da");

    const game::Combat::RemoteHero* known = p.hs->combat().remote_hero(p.player());
    check(
        known && known->has_block && known->block.experience_factor == p.cs->character().block().experience_factor,
        fmt("Erfahrungsfaktor beim Host %.2f, beim Spieler %.2f", known ? double(known->block.experience_factor) : -1.0,
            double(p.cs->character().block().experience_factor)));
    // Der Spieler tötet: beide bekommen ihren Anteil, bei gleicher Stufe gleich viel.
    const uint32_t xh = p.hs->character().experience(), xc = p.cs->character().experience();
    p.cs->combat().set_cheat_kill(true);
    p.cs->combat().attack_until_dead(p.cw->local_of(foe));
    p.until(450, [&] { return down(*p.hs, foe); });
    p.steps(20);
    const uint32_t gh = p.hs->character().experience() - xh, gc = p.cs->character().experience() - xc;
    check(gh > 0 && gc > 0, fmt("beide bekommen Erfahrung (Host %u, Spieler %u)", gh, gc));
    check(gh == gc || gh + 1 == gc || gh == gc + 1, "gleiche Stufe, gleicher Anteil");
    check(p.hw->stats().experience_sent == 1, "der Host hat dem Spieler seinen Anteil geschickt");

    // Der Host tötet: der Spieler bekommt auch hier seinen Anteil.
    const uint32_t xc2 = p.cs->character().experience(), xh2 = p.hs->character().experience();
    p.hs->combat().set_cheat_kill(true);
    p.hs->combat().attack_until_dead(foe2);
    p.until(450, [&] { return down(*p.hs, foe2); });
    p.steps(20);
    check(p.hs->character().experience() > xh2 && p.cs->character().experience() > xc2,
          "auch beim Treffer des Hosts bekommt der Spieler seinen Anteil");

    // Steht der Spieler weit weg (über 2.000 Einheiten), bekommt er nichts, der Host den ganzen Topf.
    const uint32_t far_foe = spawn(*p.hs, 76, 3);
    int gx = 3237 + 48, gy = 2527;
    check(walkable_near(*p.cs, &gx, &gy), "ferne Zelle");
    p.cs->game().place_hero(game::CellPos{gx, gy, 0});
    p.steps(45);
    check(std::hypot(creature(*p.hs, far_foe)->x - p.cs->game().hero().x,
                     creature(*p.hs, far_foe)->y - p.cs->game().hero().y) > 2100,
          "der Spieler steht über 2.000 Einheiten von der Kreatur");
    const uint32_t xc3 = p.cs->character().experience(), xh3 = p.hs->character().experience();
    p.hs->combat().attack_until_dead(far_foe);
    p.until(450, [&] { return down(*p.hs, far_foe); });
    p.steps(20);
    check(p.hs->character().experience() > xh3 && p.cs->character().experience() == xc3,
          "wer weit weg steht, geht leer aus");
}

SACRED_TEST_DATA(net_world_shared_loot) {
    Vfs vfs(game_dir, "");
    Pair p(vfs, true);
    p.steps(45);
    p.close_windows();
    check(p.client->connected() && p.cw, "verbunden");
    const game::Hero& h = p.hs->game().hero();
    // Der Host legt zwei Gegenstände und einen Goldhaufen neben die Helden, dazu einen Skriptgegenstand.
    interact::LootItem sword, gold;
    sword.type = 1724;
    gold.type = 5132;
    gold.gold = 25;
    const size_t base = p.hi->ground_items().size();
    p.hi->drop_loot({sword, gold}, h.x + 120, h.y, h.floor);
    p.hi->drop_loot({sword}, h.x, h.y + 120, h.floor);
    check(p.hi->ground_items().size() == base + 3, "drei Gegenstände beim Host");
    p.steps(30);
    size_t shared = 0;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote) ++shared;
    check(shared == 3, fmt("alle drei liegen auch beim Spieler (%u)", unsigned(shared)));
    uint32_t sword_id = 0, gold_id = 0;
    for (const interact::GroundItem& g : p.hi->ground_items()) {
        if (g.scripted || g.remote) continue;
        if (g.item.type == 5132) gold_id = g.object;
        if (g.item.type == 1724 && !sword_id) sword_id = g.object;
    }
    check(sword_id && gold_id, "Kennungen beim Host");

    // Der Spieler nimmt das Gold: es geht in seine Ablage, nicht in die des Hosts.
    const interact::GroundItem* mirror_gold = nullptr;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote == gold_id) mirror_gold = &g;
    check(mirror_gold && mirror_gold->item.gold == 25, "das Gold ist mit seiner Menge angekommen");
    const uint32_t mirror_obj = mirror_gold ? mirror_gold->object : 0;
    p.cs->game().place_hero(game::CellPos{p.hs->game().hero().cell_x() + 2, p.hs->game().hero().cell_y(), 0});
    p.steps(5);
    check(p.ci->click_object(mirror_obj), "Klick auf das Gold beim Spieler");
    p.until(240, [&] { return p.ci->bag().gold() > 0; });
    check(p.ci->bag().gold() == 25 && p.hi->bag().gold() == 0, "Gold je Spieler: beim Spieler, nicht beim Host");
    p.steps(15);
    bool gold_left = false;
    for (const interact::GroundItem& g : p.hi->ground_items()) gold_left = gold_left || g.object == gold_id;
    for (const interact::GroundItem& g : p.ci->ground_items()) gold_left = gold_left || g.remote == gold_id;
    check(!gold_left, "das Gold liegt bei keinem mehr");
    check(p.hw->stats().claims == 1, "der Host hat einen Anspruch angenommen");

    // Wer zuerst kommt: der Host hebt das Schwert auf, der Anspruch des Spielers wird abgelehnt (es ist weg).
    const uint32_t first = sword_id;
    check(p.hi->click_object(first), "der Host hebt das Schwert auf (er steht davor)");
    p.until(240, [&] { return !p.hi->bag().items().empty(); });
    check(p.hi->bag().items().size() == 1, "das Schwert liegt beim Host");
    p.steps(15);
    int still = 0;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote == first) ++still;
    check(still == 0, "beim Spieler ist es verschwunden");
    // Das zweite Schwert nimmt der Spieler, der Host sieht es nicht mehr.
    uint32_t second = 0;
    for (const interact::GroundItem& g : p.hi->ground_items())
        if (!g.scripted && g.item.type == 1724) second = g.object;
    uint32_t mirror2 = 0;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote == second) mirror2 = g.object;
    check(second && mirror2, "das zweite Schwert liegt bei beiden");
    // Zu weit weg: der Anspruch scheitert, der Gegenstand bleibt liegen.
    int fx = 3237 + 20, fy = 2527;
    check(walkable_near(*p.cs, &fx, &fy), "ferne Zelle");
    p.cs->game().place_hero(game::CellPos{fx, fy, 0});
    p.steps(60);
    const uint64_t refused = p.hw->stats().claims_refused;
    net::PacketWriter claim;  // Anspruch ohne hinzugehen
    claim.u8(21);
    claim.u32(second);
    p.client->send_app(claim.data(), true);
    p.steps(30);
    check(p.hw->stats().claims_refused > refused, "zu weit weg: der Host lehnt ab");
    bool lies = false, still_shown = false;
    for (const interact::GroundItem& g : p.hi->ground_items()) lies = lies || g.object == second;
    for (const interact::GroundItem& g : p.ci->ground_items()) still_shown = still_shown || g.object == mirror2;
    check(lies && still_shown && p.ci->bag().items().empty(), "das Schwert liegt weiter, bei beiden");

    // Zu schnell geklickt: viele Ansprüche auf einmal. Was der Host nicht gewährt, bleibt liegen (nur "weg" löscht).
    for (int i = 0; i < 30; ++i) p.hi->drop_loot({sword}, p.hs->game().hero().x, p.hs->game().hero().y + 60, 0);
    p.steps(30);
    std::vector<uint32_t> piled;
    for (const interact::GroundItem& g : p.hi->ground_items())
        if (!g.scripted && !g.remote && g.item.type == 1724) piled.push_back(g.object);
    check(piled.size() >= 30, "ein Haufen beim Host");
    const uint64_t claims_before = p.hw->stats().claims + p.hw->stats().claims_refused;
    for (uint32_t id : piled) {
        net::PacketWriter w;
        w.u8(21);
        w.u32(id);
        p.client->send_app(w.data(), true);
    }
    p.until(90, [&] { return p.hw->stats().claims + p.hw->stats().claims_refused >= claims_before + piled.size(); });
    p.steps(30);
    size_t shown = 0;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote && g.item.type == 1724) ++shown;
    check(shown == piled.size() && p.ci->bag().items().empty(),
          fmt("nichts verschwindet beim Spieler (%u von %u)", unsigned(shown), unsigned(piled.size())));
}

SACRED_TEST_DATA(net_world_loot_from_guest_kill) {
    Vfs vfs(game_dir, "");
    Pair p(vfs, true);
    p.steps(45);
    // Mehrere Tötungen durch den Spieler: was fällt, liegt beim Host und beim Spieler.
    p.cs->combat().set_cheat_kill(true);
    int kills = 0;
    uint64_t drops_before = p.hs->combat().stats().drops;
    for (int i = 0; i < 12; ++i) {
        const uint32_t foe = spawn(*p.hs, 5, 3);
        if (!foe) continue;
        p.steps(15);
        const uint32_t local = p.cw->local_of(foe);
        if (!local) continue;
        p.cs->combat().attack_until_dead(local);
        if (p.until(450, [&] { return down(*p.hs, foe); })) ++kills;
        p.steps(10);
    }
    check(kills >= 8, fmt("%d Tötungen durch den Spieler", kills));
    const uint64_t dropped = p.hs->combat().stats().drops - drops_before;
    check(dropped > 0, fmt("die Tötungen haben %u Stücke Beute fallen lassen", unsigned(dropped)));
    p.steps(30);
    size_t at_host = 0, at_guest = 0;
    for (const interact::GroundItem& g : p.hi->ground_items())
        if (!g.scripted && !g.remote) ++at_host;
    for (const interact::GroundItem& g : p.ci->ground_items())
        if (g.remote) ++at_guest;
    check(at_host > 0 && at_guest == at_host,
          fmt("Beute liegt bei beiden (%u und %u)", unsigned(at_host), unsigned(at_guest)));
}

SACRED_TEST_DATA(net_world_art_effects) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);
    const uint32_t foe = spawn(*p.hs, 5, 3);
    check(foe != 0, "Kreatur");
    p.steps(45);
    const uint32_t local = p.cw ? p.cw->local_of(foe) : 0;
    check(local != 0, "Abbild");

    // Der Spieler wirft ein Abbild zurück und verwirrt es: beides wirkt beim Host.
    game::Combat::ArtEffect calm;
    calm.kind = game::Combat::ArtEffect::Kind::Calm;
    calm.amount = 6;
    check(p.cs->combat().report_art_effect(local, calm), "die Wirkung geht an den Host");
    p.steps(10);
    check(p.hw->stats().effects == 1 && p.hs->combat().arts().confused(foe), "beim Host ist die Kreatur verwirrt");
    check(p.hs->combat().arts().held_left(foe) > 3.0, "für die gemeldete Zeit");
    game::Combat::ArtEffect knock;
    knock.kind = game::Combat::ArtEffect::Kind::Knock;
    knock.amount = 120;
    knock.dx = 1;
    const double x0 = creature(*p.hs, foe)->x;
    check(p.cs->combat().report_art_effect(local, knock), "Rückstoß geht an den Host");
    p.steps(40);
    check(p.hw->stats().effects == 2 && std::fabs(creature(*p.hs, foe)->x - x0) > 40,
          "und schiebt die Kreatur beim Host");

    // Kein Abbild, kein Weg zum Host.
    game::Combat::ArtEffect none;
    check(!p.hs->combat().report_art_effect(foe, none), "beim Host selbst gibt es keine Meldung");

    // Unsinn und zu viel lehnt der Host ab: zu lange Verwirrung, Rückstoß über das Maß, unbekannte Art, Bekehrung eines
    // Chefs.
    const auto send_effect = [&](uint32_t id, uint8_t what, float amount, float dx, float dy) {
        net::PacketWriter w;
        w.u8(20);
        w.u32(id);
        w.u8(what);
        w.f32(amount);
        w.f32(dx);
        w.f32(dy);
        p.client->send_app(w.data(), true);
        p.steps(6);
    };
    const uint64_t refused = p.hw->stats().effects_refused;
    send_effect(foe, 2, 100000.0f, 0, 0);
    send_effect(foe, 1, 5000.0f, 1, 0);
    send_effect(foe, 9, 1.0f, 0, 0);
    send_effect(foe, 1, 100.0f, std::nanf(""), 0);
    send_effect(foe + 99999, 2, 5.0f, 0, 0);
    check(p.hw->stats().effects_refused == refused + 5 && p.hw->stats().effects == 2,
          "fünf unsinnige Wirkungen abgelehnt");
    // Der Takt: viele auf einmal, nur ein Teil kommt durch.
    for (int i = 0; i < 40; ++i) {
        net::PacketWriter w;
        w.u8(20);
        w.u32(foe);
        w.u8(2);
        w.f32(1.0f);
        w.f32(0);
        w.f32(0);
        p.client->send_app(w.data(), true);
    }
    p.until(120, [&] { return p.hw->stats().effects + p.hw->stats().effects_refused >= refused + 5 + 40 + 2; });
    check(p.hw->stats().effects < 12, fmt("Takt: von 40 kamen %u durch", unsigned(p.hw->stats().effects - 2)));
}

// Die echten Künste des Spielers (Tritt mit Rückstoß, Verwirrung, Bekehrung) gegen ein Abbild: sie gehen an den Host,
// beim Spieler bleibt nichts hängen.
SACRED_TEST_DATA(net_world_arts_reach_host) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);
    p.hs->combat().set_hero_protected(true);
    p.cs->combat().set_hero_protected(true);
    const uint32_t foe = spawn(*p.hs, 76, 3);
    check(foe != 0, "Goblinkrieger beim Host");
    game::CreatureFight* hf = p.hs->combat().ensure(foe);
    hf->level = 5;
    hf->block.boss = hf->block.champion = false;
    hf->health = hf->block.max_health = 1000000;
    p.steps(45);
    const uint32_t local = p.cw ? p.cw->local_of(foe) : 0;
    check(local != 0, "Abbild beim Spieler");
    p.cs->combat().arts().learn_all();
    const auto cast = [&](int id) {
        for (HeroArt& a : p.cs->character().mutable_arts()) a.remaining = 0;
        const game::Creature* t = creature(*p.cs, local);
        const game::ArtOrder o = p.cs->combat().arts().make(uint16_t(id), local, t->x, t->y, 0);
        p.steps(2);
        p.until(1200, [&] { return !p.cs->combat().arts().busy(); });
        p.steps(10);
        return o == game::ArtOrder::Started || o == game::ArtOrder::Walking;
    };
    uint64_t effects = p.hw->stats().effects;
    check(cast(1072), "Tritt (1072) befohlen");
    check(p.hw->stats().effects > effects, "der Rückstoß des Tritts kam beim Host an");
    check(p.hs->combat().arts().held_left(foe) > 0 || p.hs->combat().arts().holds(foe), "dort steht die Kreatur still");
    check(!p.cs->combat().arts().holds(local), "beim Spieler gilt nichts (das Abbild gehört dem Host)");
    effects = p.hw->stats().effects;
    check(cast(18), "Verwirrung (18) befohlen");
    check(p.hw->stats().effects > effects, "die Verwirrung kam beim Host an");
    effects = p.hw->stats().effects;
    p.steps(60);
    check(cast(19), "Bekehrung (19) befohlen");
    check(p.hw->stats().effects > effects, "die Bekehrung kam beim Host an");
    check(!p.cs->combat().arts().converted(local) && !p.cs->combat().arts().holds(local),
          "beim Spieler bleibt nichts hängen");
    check(p.hw->stats().effects_refused == 0, "der Host hat nichts davon abgelehnt");
}

SACRED_TEST_DATA(net_world_validation) {
    Vfs vfs(game_dir, "");
    Pair p(vfs);
    const uint32_t foe = spawn(*p.hs, 5, 3);
    check(foe != 0, "Kreatur");
    p.steps(45);
    const rules::CombatBlock good = p.cs->character().block();
    const auto strike = [&](const rules::CombatBlock& b, const rules::StrikeContext& c, uint32_t id) {
        net::PacketWriter w;
        w.u8(17);
        w.u32(id);
        coop::write_strike(w, b, c);
        p.client->send_app(w.data(), true);
        p.steps(4);
    };
    const int health = p.hs->combat().ensure(foe)->health;

    // Gefälschte Kampfwerte, Zauber über dem Maß, fremde Kreatur: nichts davon trifft.
    rules::CombatBlock forged = good;
    forged.damage_max[0] = 9e8f;
    forged.damage_min[0] = 9e8f;
    strike(forged, rules::StrikeContext(), foe);
    forged = good;
    forged.level = 900;
    strike(forged, rules::StrikeContext(), foe);
    rules::StrikeContext big;
    big.spell = true;
    big.fixed_damage[0] = 500000;
    strike(good, big, foe);
    strike(good, rules::StrikeContext(), 424242);
    check(p.hw->stats().strikes == 0 && p.hw->stats().strikes_refused == 4, "vier gefälschte Schläge abgelehnt");
    const game::CreatureFight* f = p.hs->combat().fight(foe);
    check(!f || f->health == health, "die Kreatur hat nichts abbekommen");

    // Ein gültiger Schlag trifft und die Kreatur wendet sich dem Schläger zu.
    rules::StrikeContext small;
    small.spell = true;
    small.fixed_damage[0] = 2;
    strike(good, small, foe);
    check(p.hw->stats().strikes == 1, "ein gültiger Schlag kommt an");
    f = p.hs->combat().fight(foe);
    check(f && f->health <= health && f->target == game::Combat::kRemoteHeroBase + p.player(),
          "die Kreatur wendet sich dem Spieler zu");

    // Ein Flächenzauber über ein Rudel: acht Ziele, je dreimal in einem Zug. Das ist ehrliches Spiel und kommt durch.
    std::vector<uint32_t> pack;
    pack.reserve(8);
    for (int i = 0; i < 8; ++i) pack.push_back(spawn(*p.hs, 5, 3));
    const uint64_t area_before = p.hw->stats().strikes, area_refused = p.hw->stats().strikes_refused;
    for (int round = 0; round < 3; ++round)
        for (uint32_t id : pack) {
            net::PacketWriter w;
            w.u8(17);
            w.u32(id);
            coop::write_strike(w, good, small);
            p.client->send_app(w.data(), true);
        }
    p.until(120,
            [&] { return p.hw->stats().strikes + p.hw->stats().strikes_refused >= area_before + area_refused + 24; });
    check(p.hw->stats().strikes == area_before + 24 && p.hw->stats().strikes_refused == area_refused,
          fmt("Flächenzauber über acht Ziele: %u von 24 Treffern angenommen",
              unsigned(p.hw->stats().strikes - area_before)));

    // Schlagtakt: 200 Schläge auf einmal, nur ein Teil kommt durch.
    const uint64_t accepted = p.hw->stats().strikes;
    for (int i = 0; i < 200; ++i) {
        net::PacketWriter w;
        w.u8(17);
        w.u32(foe);
        coop::write_strike(w, good, small);
        p.client->send_app(w.data(), true);
    }
    p.until(120, [&] { return p.hw->stats().strikes + p.hw->stats().strikes_refused >= accepted + 4 + 200; });
    check(p.hw->stats().strikes - accepted <= 14 && p.hw->stats().strikes_refused > 100,
          fmt("Takt: von 200 Schlägen kamen %u durch", unsigned(p.hw->stats().strikes - accepted)));

    // Kaputte Kampfwerte beim Melden bleiben ohne Wirkung auf die bekannten.
    const uint64_t blocks = p.hw->stats().blocks;
    net::PacketWriter w;
    w.u8(18);
    rules::CombatBlock bad = good;
    bad.attack = 5e9f;
    coop::write_hero_block(w, bad);
    p.client->send_app(w.data(), true);
    p.steps(6);
    check(p.hw->stats().blocks == blocks && p.hw->stats().blocks_refused >= 1,
          "gefälschte Kampfwerte werden nicht übernommen");
    const game::Combat::RemoteHero* rh = p.hs->combat().remote_hero(p.player());
    check(rh && rh->block.attack == good.attack, "der Host behält die letzten gültigen");
}
