#include "coop/net_world.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "game/actors.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "net/protocol.h"
#include "net/wire.h"

namespace sacred::coop {
namespace {

// Erstes Byte jeder App-Nachricht.
enum class Msg : uint8_t {
    Reset = 1,   // Host: alle Abbilder weg, es folgt der ganze Stand
    Spawn = 2,   // Host: Art neuer Kreaturen
    Remove = 3,  // Host: Kreaturen weg
    States = 4,  // Host, unzuverlässig: Lage und Kampf
    Ready = 16,  // Spieler, unzuverlässig, zweimal je Sekunde: Epoche und Ort seines Helden
    Strike = 17  // Spieler: ein Schlag
};

constexpr size_t kBatchBytes = 1100;
constexpr double kSendEvery = 0.1, kReadyEvery = 0.5;
constexpr double kShowRange = 3500.0, kDropRange = 4200.0;  // um den Helden des Spielers
constexpr double kStrikeRange = 1500.0;                     // weiter weg trifft kein Schlag (Zauber eingerechnet)

bool is_foe(const game::Creature& c) {
    return c.hostile || (c.flags & 1u) != 0;
}

game::Creature* find(game::GameSession& s, uint32_t id) {
    for (game::Creature& c : s.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

// Sammelt Einträge zu Nachrichten bis kBatchBytes.
class Batch {
public:
    explicit Batch(Msg kind) : kind_(kind) {}
    template <typename Send>
    void add(const net::PacketWriter& entry, Send send) {
        if (w_.size() + entry.size() > kBatchBytes) flush(send);
        if (w_.size() == 0) w_.u8(uint8_t(kind_));
        w_.bytes(entry.data().data(), entry.size());
    }
    template <typename Send>
    void flush(Send send) {
        if (w_.size() != 0) send(w_.data());
        w_ = net::PacketWriter();
    }

private:
    Msg kind_;
    net::PacketWriter w_;
};

}  // namespace

void write_strike(net::PacketWriter& w, const rules::CombatBlock& b, const rules::StrikeContext& c) {
    w.u16(uint16_t(b.level));
    for (int v : b.attributes) w.u32(uint32_t(v));
    for (const rules::PerKind* k : {&b.damage_min, &b.damage_max, &b.damage_factor, &b.spell_factor, &b.resistance})
        for (float v : *k) w.f32(v);
    w.f32(b.attack);
    w.f32(b.defense);
    w.f32(b.attack_factor);
    w.f32(b.defense_factor);
    const size_t n = (std::min)(b.skills.size(), size_t(64));
    w.u8(uint8_t(n));
    for (size_t i = 0; i < n; ++i) {
        w.u8(uint8_t(b.skills[i].id));
        w.u16(uint16_t(b.skills[i].level));
    }
    w.u8(uint8_t((c.attacker_weapon ? 1 : 0) | (c.spell ? 2 : 0)));
    w.f32(c.event_factor);
    w.f32(c.attack_factor);
    w.f32(c.range_factor);
    for (float v : c.fixed_damage) w.f32(v);
}

bool read_strike(net::PacketReader& r, rules::CombatBlock* b, rules::StrikeContext* c) {
    bool sane = true;
    const auto num = [&] {
        const float v = r.f32();
        sane = sane && std::isfinite(v) && std::fabs(v) < 1e7f;
        return v;
    };
    *b = rules::CombatBlock();
    *c = rules::StrikeContext();
    b->hero = true;
    b->level = r.u16();
    for (int& v : b->attributes) v = int(r.u32());
    for (rules::PerKind* k : {&b->damage_min, &b->damage_max, &b->damage_factor, &b->spell_factor, &b->resistance})
        for (float& v : *k) v = num();
    b->attack = num();
    b->defense = num();
    b->attack_factor = num();
    b->defense_factor = num();
    const int n = r.u8();
    for (int i = 0; i < n && r.ok(); ++i) {
        rules::SkillSlot s;
        s.id = r.u8();
        s.level = r.u16();
        b->skills.push_back(s);
    }
    const uint8_t bits = r.u8();
    c->attacker_weapon = (bits & 1) != 0;
    c->spell = (bits & 2) != 0;
    c->event_factor = num();
    c->attack_factor = num();
    c->range_factor = num();
    for (float& v : c->fixed_damage) v = num();
    return r.ok() && sane && b->level > 0;
}

// --- Host ---

void HostWorld::receive() {
    for (const net::AppMessage& a : host_.take_app()) {
        net::PacketReader r(a.body);
        const Msg kind = Msg(r.u8());
        if (kind == Msg::Ready) {
            const uint32_t epoch = r.u32();
            const float x = r.f32(), y = r.f32();
            if (!r.ok() || !std::isfinite(x) || !std::isfinite(y)) continue;
            Member& m = members_[a.player];
            if (m.epoch != epoch) {
                m.epoch = epoch;
                m.known.clear();
                host_.send_app(a.player, {uint8_t(Msg::Reset)}, true);
            }
            m.x = x;
            m.y = y;
        } else if (kind == Msg::Strike) {
            const uint32_t id = r.u32();
            rules::CombatBlock block;
            rules::StrikeContext ctx;
            const auto it = members_.find(a.player);
            if (!read_strike(r, &block, &ctx) || it == members_.end()) continue;
            const game::Creature* c = find(s_, id);
            if (c && std::hypot(c->x - it->second.x, c->y - it->second.y) <= kStrikeRange)
                s_.combat().remote_strike(id, block, ctx);
        }
    }
}

void HostWorld::send(uint8_t player, Member& m) {
    Batch spawns(Msg::Spawn), removes(Msg::Remove), states(Msg::States);
    const auto reliable = [&](const std::vector<uint8_t>& b) { host_.send_app(player, b, true); };
    const auto lossy = [&](const std::vector<uint8_t>& b) { host_.send_app(player, b, false); };
    // Staut sich das Zuverlässige (viele Neue, Verlust), warten neue Kreaturen.
    const bool room = host_.pending(player) < 200;
    std::set<uint32_t> seen;
    for (const game::Creature& c : s_.population().creatures()) {
        const bool known = m.known.count(c.id) != 0;
        if (c.gone || (!known && !is_foe(c))) continue;
        if (std::hypot(c.x - m.x, c.y - m.y) > (known ? kDropRange : kShowRange)) continue;
        if (!known) {
            if (!room) continue;
            net::PacketWriter w;
            w.u32(c.id);
            w.u32(uint32_t(c.type));
            const size_t n = (std::min)(c.equipment.size(), size_t(16));
            w.u8(uint8_t(n));
            for (size_t i = 0; i < n; ++i) w.u32(uint32_t(c.equipment[i]));
            w.str(c.name, 40);
            spawns.add(w, reliable);
            m.known.insert(c.id);
        }
        seen.insert(c.id);
        const game::CreatureFight* f = s_.combat().fight(c.id);
        net::PacketWriter w;
        w.u32(c.id);
        w.f32(float(c.x));
        w.f32(float(c.y));
        w.i8(int8_t(c.floor));
        w.u16(net::heading_from_dir(c.dir_x, c.dir_y));
        w.u8(uint8_t(c.stride));
        // Ohne Kampfzustand: noch nie berührt (Stufe 0 heißt "unbekannt").
        w.u8(f ? uint8_t(f->phase) : 0);
        w.u16(f ? uint16_t(f->level) : 0);
        w.u32(f ? uint32_t((std::max)(0, f->health)) : 0);
        w.u32(f ? uint32_t((std::max)(0, f->block.max_health)) : 0);
        w.f32(f ? float(f->phase_time) : 0);
        w.f32(f ? float(f->strike_rate) : 1);
        w.u8(f ? uint8_t(f->death_slot) : 174);
        w.f32(f ? float(f->death_len) : 1.5f);
        states.add(w, lossy);
    }
    for (auto it = m.known.begin(); it != m.known.end();) {
        if (seen.count(*it)) {
            ++it;
            continue;
        }
        net::PacketWriter w;
        w.u32(*it);
        removes.add(w, reliable);
        it = m.known.erase(it);
    }
    // Kommt ein Zustand vor der Art an, verwirft ihn der Spieler; der nächste folgt nach 0,1 s.
    spawns.flush(reliable);
    removes.flush(reliable);
    states.flush(lossy);
}

void HostWorld::frame(double now) {
    receive();
    for (auto it = members_.begin(); it != members_.end();) {
        const auto& ps = host_.players();
        const bool there =
            std::any_of(ps.begin(), ps.end(), [&](const net::RemotePlayer& p) { return p.id == it->first; });
        it = there ? std::next(it) : members_.erase(it);
    }
    if (now - last_send_ < kSendEvery) return;
    last_send_ = now;
    for (auto& kv : members_) send(kv.first, kv.second);
}

// --- Spieler ---

ClientWorld::ClientWorld(net::NetClient& client, game::GameSession& s) : client_(client), s_(s) {
    static std::atomic<uint32_t> next{1};  // je geladener Sitzung eine neue Epoche
    epoch_ = next++;
    s_.combat().set_strike_hook([this](uint32_t local, const rules::StrikeContext& ctx) {
        for (const auto& kv : mirrors_) {
            if (kv.second.local != local) continue;
            net::PacketWriter w;
            w.u8(uint8_t(Msg::Strike));
            w.u32(kv.first);
            write_strike(w, s_.character().block(), ctx);
            client_.send_app(w.data(), true);
            return;
        }
    });
}

uint32_t ClientWorld::local_of(uint32_t host_id) const {
    const auto it = mirrors_.find(host_id);
    return it == mirrors_.end() ? 0 : it->second.local;
}

void ClientWorld::remove_all() {
    for (const auto& kv : mirrors_)
        if (game::Creature* c = find(s_, kv.second.local)) c->gone = true;
    mirrors_.clear();
}

void ClientWorld::detach() {
    s_.combat().set_strike_hook(nullptr);
    for (game::Creature& c : s_.population().creatures())
        if (c.remote) {
            c.remote = false;
            c.fighting = c.dead;
        }
    mirrors_.clear();
}

void ClientWorld::apply(net::PacketReader& r, double now) {
    const uint32_t id = r.u32();
    net::HeroNetState st;
    st.x = r.f32();
    st.y = r.f32();
    st.floor = int8_t(r.u8());
    st.heading = r.u16();
    st.gait = r.u8();
    const uint8_t phase = r.u8();
    const int level = r.u16();
    const int health = int(r.u32()), max_health = int(r.u32());
    const float phase_time = r.f32(), strike_rate = r.f32();
    const int death_slot = r.u8();
    const float death_len = r.f32();
    const auto it = mirrors_.find(id);
    if (!r.ok() || it == mirrors_.end() || !net::hero_state_sane(st) ||
        phase > uint8_t(game::CreatureFight::Phase::Dead))
        return;
    Mirror& m = it->second;
    game::Creature* c = m.local ? find(s_, m.local) : nullptr;
    if (!c) {  // neu, oder ein Skript hat das Abbild entfernt
        game::Creature n;
        n.type = m.type;
        n.equipment = m.equipment;
        n.name = m.name;
        n.level = level;
        n.origin = game::Origin::Script;  // bleibt beim Verlassen des Sektors, nur der Host entfernt es
        n.hostile = true;
        n.flags = 1;
        n.flags_set = true;
        n.remote = n.settled = n.fighting = true;
        n.x = n.home_x = st.x;
        n.y = n.home_y = st.y;
        // NOLINTNEXTLINE(bugprone-signed-char-misuse): Stockwerk ist eine kleine Zahl mit Vorzeichen
        n.floor = n.home_floor = st.floor;
        c = &s_.population().add_creature(n);
        m.local = c->id;
        m.has_state = false;
    }
    m.path.push(uint32_t(int64_t(now * 1000.0) & 0xffffffff), st, now);
    game::CreatureFight* f = s_.combat().ensure(m.local);
    if (!f) return;
    const auto p = game::CreatureFight::Phase(phase);
    const bool down = p == game::CreatureFight::Phase::Dying || p == game::CreatureFight::Phase::Dead;
    if (level > 0) {
        f->level = level;
        f->block.max_health = max_health;
        f->health = health;
    }
    f->phase = p;
    f->phase_time = phase_time;
    f->strike_rate = strike_rate;
    f->death_slot = death_slot;
    f->death_len = death_len;
    c->dead = down;
    const int shown = f->health;
    if (m.has_state && m.alive) {
        const int lost = (std::max)(0, m.health - shown);
        if (lost > 0 && !down) f->hit_clip = 0;
        if (lost > 0 || down) s_.combat().remote_result(m.local, lost, down);
    }
    m.has_state = true;
    m.alive = !down;
    m.health = shown;
}

void ClientWorld::receive(double now) {
    for (const net::AppMessage& a : client_.take_app()) {
        net::PacketReader r(a.body);
        const Msg kind = Msg(r.u8());
        if (kind == Msg::Reset) remove_all();
        while (r.ok() && r.remaining() > 0) {
            if (kind == Msg::States) {
                apply(r, now);
            } else if (kind == Msg::Spawn) {
                const uint32_t id = r.u32();
                Mirror m;
                m.type = int32_t(r.u32());
                const int n = r.u8();
                for (int i = 0; i < n && r.ok(); ++i) m.equipment.push_back(int32_t(r.u32()));
                m.name = r.str(40);
                if (!r.ok() || m.type <= 0 || size_t(m.type) >= s_.data().items.size()) break;
                // Die eigene Figur gleichen Namens (friedlich, beim Host feindlich geworden) weicht dem Abbild.
                if (!m.name.empty())
                    for (game::Creature& c : s_.population().creatures())
                        if (!c.remote && c.name == m.name && c.type == m.type) c.gone = true;
                mirrors_.emplace(id, std::move(m));
            } else if (kind == Msg::Remove) {
                const auto it = mirrors_.find(r.u32());
                if (it == mirrors_.end()) continue;
                if (game::Creature* c = find(s_, it->second.local)) c->gone = true;
                mirrors_.erase(it);
            } else {
                break;
            }
        }
    }
}

void ClientWorld::frame(double now, double dt) {
    if (!client_.connected()) {
        lost_ = true;
        if (client_.state() != net::NetClient::State::Reconnecting) detach();  // Sitzung vorbei: allein weiter
        return;
    }
    if (lost_) {  // neu verbunden: alles noch einmal holen
        lost_ = false;
        epoch_ += 0x10000;
        remove_all();
    }
    receive(now);
    // Eigene feindliche Kreaturen (Startskript, Füllungen) weichen denen des Hosts.
    for (game::Creature& c : s_.population().creatures())
        if (!c.remote && !c.gone && is_foe(c) && !c.follows()) c.gone = true;
    const double rate = s_.types().clip_rate();
    for (auto& kv : mirrors_) {
        game::Creature* c = kv.second.local ? find(s_, kv.second.local) : nullptr;
        if (!c) continue;
        net::HeroNetState st;
        double speed = 0;
        if (kv.second.path.sample(now, &st, &speed)) {
            c->x = st.x;
            c->y = st.y;
            // NOLINTNEXTLINE(bugprone-signed-char-misuse): Stockwerk ist eine kleine Zahl mit Vorzeichen
            c->floor = st.floor;
            net::dir_from_heading(st.heading, &c->dir_x, &c->dir_y);
            const auto stride = game::Stride(st.gait <= 2 ? st.gait : 0);
            if (stride != c->stride) c->clip_time = 0;
            c->stride = stride;
        }
        c->clip_time += dt * (c->stride == game::Stride::Stand ? s_.types().game_speed() : rate);
        if (game::CreatureFight* f = s_.combat().ensure(c->id)) {
            f->phase_time += dt;
            if (f->hit_clip >= 0) {
                f->hit_clip += dt;
                if (f->hit_clip > 0.5) f->hit_clip = -1;
            }
        }
    }
    if (now - last_ready_ >= kReadyEvery) {
        last_ready_ = now;
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Ready));
        w.u32(epoch_);
        w.f32(float(s_.game().hero().x));
        w.f32(float(s_.game().hero().y));
        client_.send_app(w.data(), false);
    }
}

}  // namespace sacred::coop
