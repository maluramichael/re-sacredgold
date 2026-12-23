// The night form of the Vampiress as the other players see it (coop/remote_forms.h, docs/combat/nachtform.md): a player
// casts in a game session of their own, the host watches in his, a third one joins later.
#include "art_fixture.h"
#include "coop/remote_forms.h"
#include "model/outfit.h"
#include "net/peers.h"
#include "net_memory.h"
#include "scene/scene_outfit.h"

namespace {

// What one engine sees of the Vampiress.
struct Watcher {
    coop::RemoteForms forms;
    uint32_t type = 0;
    net::HeroNetState state;
    net::HeroLook look;
    size_t comets = 0;  // most at once
    std::vector<game::ArtFx> fx;
    std::vector<uint16_t> sounds;

    void frame(game::GameSession& s, const std::vector<net::RemotePlayer>& players, uint8_t caster, double now) {
        forms.begin();
        for (const net::RemotePlayer& p : players) {
            net::HeroNetState st;
            if (!p.states.sample(now, &st)) continue;
            forms.hero(s, p.id, p.hero_class, st);
            if (p.id != caster) continue;
            type = coop::shown_type(p.hero_class, st);
            state = st;
            look = p.look;
        }
        forms.end();
        comets = (std::max)(comets, forms.visuals().size());
        for (const game::ArtFx& e : forms.take_fx()) fx.push_back(e);
        for (const game::CombatEvent& e : forms.take_sounds()) sounds.push_back(e.sound);
    }
    void forget() {
        comets = 0;
        fx.clear();
        sounds.clear();
    }
    bool effect(game::ArtFx::Role role, uint32_t color) const {
        return fx.size() == 1 && fx[0].art == 1022 && fx[0].role == role && fx[0].color == color;
    }
};

struct Party {
    ArtFixture caster, watcher;
    Wire wire;
    End host_end{wire, 1000}, caster_end{wire, 2000}, late_end{wire, 3000};
    net::NetHost host;
    net::NetClient client;
    std::unique_ptr<net::NetClient> late;
    Watcher at_host, at_late;
    double now = 0;

    static net::NetIdentity identity(uint32_t hero_class) {
        net::NetIdentity id;
        id.hero_class = hero_class;
        return id;
    }
    explicit Party(const std::string& dir)
        : caster(dir, 6),
          watcher(dir, 1),
          host(host_end, net::SessionSettings(), identity(1), 1),
          client(caster_end, host_end.local_address(), identity(6), 2) {}

    void step() {
        now += kDt;
        caster.run(kDt);
        client.set_local_state(coop::hero_state(*caster.s));
        client.set_local_look(coop::hero_look(*caster.s));
        host.set_local_state(coop::hero_state(*watcher.s));
        client.update(now);
        host.update(now);
        at_host.frame(*watcher.s, host.players(), client.local_id(), now);
        if (!late) return;
        late->update(now);
        at_late.frame(*watcher.s, late->players(), client.local_id(), now);
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) step();
    }
    // Casts and waits until the motion is over and has reached the others.
    bool cast(uint16_t art) {
        caster.recharge();
        const game::Hero& h = caster.hero();
        if (!started(caster.arts().make(art, 0, h.x, h.y, 0))) return false;
        while (caster.arts().busy()) step();
        run(0.4);
        return true;
    }
    void join_late() {
        late = std::make_unique<net::NetClient>(late_end, host_end.local_address(), identity(2), 3);
        run(1.0);
    }
};

// Pieces and motions the watcher draws for what he got.
void check_look(Party& p, const Watcher& w, const std::string& who) {
    const GameData& g = p.watcher.s->data();
    const std::vector<OutfitPiece> pieces = hero_outfit(g.items, w.type, w.look.worn);
    bool shimmer = !pieces.empty(), hands = false;
    for (const OutfitPiece& o : pieces) {
        shimmer = shimmer && o.shimmer;
        hands = hands || o.slot == rules::kLeftHand || o.slot == rules::kRightHand;
    }
    const bool night = w.type == 7;
    check(w.look.worn == scene::worn_slots(p.caster.ch().inventory()) && shimmer == night && hands != night,
          who + ": her " + std::to_string(pieces.size()) + " pieces, " + (night ? "shimmering" : "with the weapon"));
    const int wc = motion_weapon_class(g.weapons, w.type, w.look.worn);
    check(wc == p.caster.combat().hero_pose().weapon_class && (wc == 0) == night,
          who + ": motions of weapon class " + std::to_string(wc));
}

// Something to wear and a sword, so that both forms differ.
void dress(ArtFixture& f) {
    const GameData& g = f.s->data();
    game::HeroInventory& inv = f.ch().inventory();
    bool body = false, sword = inv.equipped(rules::kRightHand) != 0;
    for (uint32_t type = 1; type < g.items.size() && !(body && sword); ++type) {
        const WeaponRecord* w = g.weapons.find(type);
        const game::InventoryItem it = game::make_inventory_item(g, type);
        const bool blade = w && it.category == rules::cat::Weapon && it.weapon_kind == 1;
        if (g.items[type].name().empty() || (blade ? sword : body || !w)) continue;
        const int slot = rules::first_free_slot(6, inv.worn(), it.category, type, it.weapon_kind);
        if (slot < 0 || (!blade && !outfit_slot_shown(slot)) || !inv.add_equipped(it, slot)) continue;
        (blade ? sword : body) = true;
    }
    f.ch().refresh();
    f.run(kDt);
    check(body && sword, "she wears a piece and holds a sword");
}

void check_into_the_night(Party& p) {
    p.at_host.forget();
    check(p.cast(1022) && p.caster.combat().hero_type() == 7, "she casts 1022");
    check(p.at_host.type == 7, "the host sees type " + std::to_string(p.at_host.type));
    check(p.at_host.comets == 6 && p.at_host.effect(game::ArtFx::Role::Self, 0xff8030a0u) &&
              p.at_host.sounds == std::vector<uint16_t>{2079},
          "with balls of light, the column of fire and the sound, once each");
    check_look(p, p.at_host, "host, night");
}

void check_late_player(Party& p) {
    p.join_late();
    check(p.late->connected() && p.at_late.type == 7, "who joins later sees her in the night form");
    check(p.at_late.fx.empty() && p.at_late.sounds.empty() && p.at_late.comets == 0, "without the change before");
    check_look(p, p.at_late, "late player, night");
}

void check_back_by_art(Party& p) {
    p.at_host.forget();
    check(p.cast(1023), "she casts 1023");
    check(p.at_host.type == 6 && p.at_late.type == 6, "both see type 6 again");
    check(p.at_host.comets == 0 && p.at_host.effect(game::ArtFx::Role::Self, 0xffd0a0a0u) && p.at_host.sounds.empty(),
          "the way back has the fire, but no balls of light and no sound");
    check_look(p, p.at_host, "host, day");
}

void check_back_by_time(Party& p) {
    check(p.cast(1022) && p.at_host.type == 7 && p.at_late.type == 7, "into the night form again");
    p.at_host.forget();
    p.at_late.forget();
    for (int i = 0; i < 70 && p.caster.arts().night_form(); ++i) p.run(1.0);
    p.run(0.4);
    check(p.at_host.type == 6 && p.at_late.type == 6, "the time is over: both see type 6");
    for (const Watcher* w : {&p.at_host, &p.at_late})
        check(w->effect(game::ArtFx::Role::There, 0xffff8080u) && w->sounds == std::vector<uint16_t>{2085},
              "with the ring and its sound");
}

}  // namespace

SACRED_TEST(net_form_wire) {
    using namespace net;
    uint32_t t = 0;
    HeroNetState night;
    night.form = 7;
    night.change = FormChange::ToDay;
    night.change_ms = 900;
    night.change_ms_len = 2100;
    std::vector<uint8_t> ob = encode_own_state(5, night);
    PacketReader own(ob);
    HeroNetState n2;
    check(decode_own_state(own, &t, &n2) && n2.form == 7 && n2.change == FormChange::ToDay && n2.change_ms == 900 &&
              n2.change_ms_len == 2100,
          "present form and clock of the change there and back");
    ob[ob.size() - 5] = 9;
    PacketReader odd(ob);
    check(!decode_own_state(odd, &t, &n2), "an unknown change of form is refused");
    HeroLookMsg look;
    look.id = 2;
    look.look.worn = {0, 4028, 7};
    look.look.worn[18] = 70000;
    const std::vector<uint8_t> worn_bytes = encode_hero_look(look);
    PacketReader lr(worn_bytes), lcut(worn_bytes.data(), worn_bytes.size() - 1);
    HeroLookMsg look2;
    check(decode_hero_look(lr, &look2) && look2.id == 2 && look2.look == look.look && !decode_hero_look(lcut, &look2),
          "what a hero wears there and back, a cut message is refused");
    // The clock of a change of form runs on between two samples, the form itself does not come early.
    StateBuffer c;
    HeroNetState before, after;
    before.form = 6;
    after.form = 7;
    before.change = after.change = FormChange::ToNight;
    before.change_ms = 1000;
    after.change_ms = 1050;
    c.push(0, before, 0.0);
    c.push(50, after, 0.05);
    HeroNetState o;
    c.sample(c.delay + 0.04, &o);
    check(o.form == 6 && o.change_ms > 1030 && o.change_ms < 1050, "clock of the change smoothed, form of the past");
}

SACRED_TEST(net_shown_type) {
    net::HeroNetState st;
    check(coop::shown_type(6, st) == 6, "no form sent: the class");
    st.form = 7;
    check(coop::shown_type(6, st) == 7 && coop::shown_type(1, st) == 1, "only the Vampiress has a night form");
    st.form = 200;
    check(coop::shown_type(6, st) == 6, "nonsense: the class");
    check(coop::change_part(st) < 0, "no change runs");
    st.change = net::FormChange::ToNight;
    check(coop::change_part(st) < 0, "a change without length does not count");
    st.change_ms = 500;
    st.change_ms_len = 2000;
    check(coop::change_part(st) == 0.25, "a quarter of the motion");
}

SACRED_TEST_DATA(net_night_form) {
    Party p(game_dir);
    dress(p.caster);
    p.run(1.0);
    check(p.client.connected() && p.at_host.type == 6, "the host sees the day form");
    check_look(p, p.at_host, "host, day");
    check_into_the_night(p);
    check_late_player(p);
    check_back_by_art(p);
    check_back_by_time(p);
}
