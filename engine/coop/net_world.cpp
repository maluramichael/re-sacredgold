#include "coop/net_world.h"
#include "coop/remote_forms.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "game/actors.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "interact/interaction.h"
#include "net/protocol.h"
#include "net/wire.h"

namespace sacred::coop {
namespace {

// Erstes Byte jeder App-Nachricht.
enum class Msg : uint8_t {
    Reset = 1,        // Host: alle Abbilder weg, es folgt der ganze Stand
    Spawn = 2,        // Host: Art neuer Kreaturen
    Remove = 3,       // Host: Kreaturen weg
    States = 4,       // Host, unzuverlässig: Lage und Kampf
    Hit = 5,          // Host: eine Kreatur hat den Helden des Spielers getroffen
    Experience = 6,   // Host: Erfahrung aus einer Tötung
    LootSpawn = 7,    // Host: Gegenstände liegen jetzt bei dir
    LootRemove = 8,   // Host: Gegenstände sind weg
    ClaimResult = 9,  // Host: Antwort auf einen Anspruch
    Ready = 16,       // Spieler, unzuverlässig, zweimal je Sekunde: Epoche und Ort seines Helden
    Strike = 17,      // Spieler: ein Schlag
    Block = 18,       // Spieler: Kampfwerte des Helden (bei Änderung und alle 3 s)
    Vitals = 19,      // Spieler, unzuverlässig, viermal je Sekunde: Leben
    Effect = 20,      // Spieler: Wirkung einer Kampfkunst auf eine Kreatur
    Pickup = 21,      // Spieler: Anspruch auf einen liegenden Gegenstand
    Cast = 22         // Host: a creature casts a spell (sights only, hits come as Hit)
};

// Antwort des Hosts auf einen Anspruch.
enum class Claim : uint8_t { Gone = 0, Granted = 1, Refused = 2 };

constexpr size_t kBatchBytes = 1100;
constexpr double kSendEvery = 0.1, kReadyEvery = 0.5, kLootEvery = 0.2;
constexpr double kVitalsEvery = 0.25, kBlockCheckEvery = 0.5, kBlockResendEvery = 3.0;
constexpr double kShowRange = 3500.0, kDropRange = 4200.0;  // um den Helden des Spielers
constexpr double kStrikeRange = 1500.0;                     // weiter weg trifft kein Schlag (Zauber eingerechnet)
constexpr double kPickReach = 400.0;                        // so nah muss ein Spieler beim Gegenstand stehen (Anspruch)
constexpr double kMaxKnock = 2000.0,
                 kMaxHold = 120.0;  // Rückstoß in Einheiten (der Tritt 1072 gibt 1.000), Verwirrung in s
constexpr int kLoadPerFrame = 3;    // Sektoren für ferne Spieler, die ein Bild nachlädt

bool is_foe(const game::Creature& c) {
    return c.hostile;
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

// Ein Gegenstand der Beute auf der Leitung (die Werte Feld für Feld wie im Spielstand, game/save_io.h).
void write_item(net::PacketWriter& w, const interact::LootItem& it) {
    w.u32(it.type);
    w.u16(uint16_t(it.category));
    w.u32(uint32_t(it.gold));
    w.u16(uint16_t(it.level));
    w.u8(it.made ? 1 : 0);
    const ItemValues& v = it.values;
    w.u32(v.type);
    w.u32(v.flags);
    w.u32(v.price);
    for (uint8_t x : v.sockets) w.u8(x);
    w.u8(v.required_level);
    for (uint8_t x : v.required) w.u8(x);
    w.u8(v.level);
    w.u8(v.skill);
    w.u8(v.skill_level);
    for (uint16_t x : v.damage_min) w.u16(x);
    for (uint16_t x : v.damage_max) w.u16(x);
    w.u16(uint16_t(v.attack));
    w.u16(uint16_t(v.defense));
    w.u16(uint16_t(v.value_30));
    for (int16_t x : v.resist) w.u16(uint16_t(x));
    for (uint16_t x : v.bonus_condition) w.u16(x);
    for (uint32_t x : v.bonus_effect) w.u32(x);
    for (int16_t x : v.bonus_value) w.u16(uint16_t(x));
    for (uint8_t x : v.legacy) w.u8(x);
    w.u8(v.smith_level);
    w.u32(it.name_key);
}

bool read_item(net::PacketReader& r, interact::LootItem* it, size_t item_types) {
    *it = interact::LootItem();
    it->type = r.u32();
    it->category = r.u16();
    it->gold = int(r.u32());
    it->level = r.u16();
    it->made = r.u8() != 0;
    ItemValues& v = it->values;
    v.type = r.u32();
    v.flags = r.u32();
    v.price = r.u32();
    for (uint8_t& x : v.sockets) x = r.u8();
    v.required_level = r.u8();
    for (uint8_t& x : v.required) x = r.u8();
    v.level = r.u8();
    v.skill = r.u8();
    v.skill_level = r.u8();
    for (uint16_t& x : v.damage_min) x = r.u16();
    for (uint16_t& x : v.damage_max) x = r.u16();
    v.attack = int16_t(r.u16());
    v.defense = int16_t(r.u16());
    v.value_30 = int16_t(r.u16());
    for (int16_t& x : v.resist) x = int16_t(r.u16());
    for (uint16_t& x : v.bonus_condition) x = r.u16();
    for (uint32_t& x : v.bonus_effect) x = r.u32();
    for (int16_t& x : v.bonus_value) x = int16_t(r.u16());
    for (uint8_t& x : v.legacy) x = r.u8();
    v.smith_level = r.u8();
    it->name_key = r.u32();
    return r.ok() && it->type > 0 && size_t(it->type) < item_types && it->gold >= 0;
}

void write_block(net::PacketWriter& w, const rules::CombatBlock& b) {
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
}

// false, wenn ein Wert keine endliche Zahl in vernünftigem Maß ist (der Rest wird trotzdem gelesen).
bool read_block(net::PacketReader& r, rules::CombatBlock* b) {
    bool sane = true;
    const auto num = [&] {
        const float v = r.f32();
        sane = sane && std::isfinite(v) && std::fabs(v) < 1e7f;
        return v;
    };
    *b = rules::CombatBlock();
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
    return r.ok() && sane && b->level > 0;
}

}  // namespace

void write_strike(net::PacketWriter& w, const rules::CombatBlock& b, const rules::StrikeContext& c) {
    write_block(w, b);
    w.u8(uint8_t((c.attacker_weapon ? 1 : 0) | (c.spell ? 2 : 0)));
    w.f32(c.event_factor);
    w.f32(c.attack_factor);
    w.f32(c.range_factor);
    for (float v : c.fixed_damage) w.f32(v);
}

bool read_strike(net::PacketReader& r, rules::CombatBlock* b, rules::StrikeContext* c) {
    const bool block_ok = read_block(r, b);
    bool sane = true;
    const auto num = [&] {
        const float v = r.f32();
        sane = sane && std::isfinite(v) && std::fabs(v) < 1e7f;
        return v;
    };
    *c = rules::StrikeContext();
    const uint8_t bits = r.u8();
    c->attacker_weapon = (bits & 1) != 0;
    c->spell = (bits & 2) != 0;
    c->event_factor = num();
    c->attack_factor = num();
    c->range_factor = num();
    for (float& v : c->fixed_damage) v = num();
    return block_ok && r.ok() && sane;
}

void write_hero_block(net::PacketWriter& w, const rules::CombatBlock& b) {
    write_block(w, b);
    w.u32(uint32_t((std::max)(0, b.max_health)));
    for (uint8_t v : b.damping) w.u8(v);
    w.u32(uint32_t(b.luck));
    w.f32(b.experience_percent);
    w.f32(b.experience_factor);
    w.f32(b.critical);
    w.f32(b.magic_defence);
}

bool read_hero_block(net::PacketReader& r, rules::CombatBlock* b) {
    bool ok = read_block(r, b);
    b->max_health = int(r.u32());
    for (uint8_t& v : b->damping) v = r.u8();
    b->luck = int(r.u32());
    b->experience_percent = r.f32();
    b->experience_factor = r.f32();
    b->critical = r.f32();
    b->magic_defence = r.f32();
    ok = ok && std::isfinite(b->experience_percent) && std::isfinite(b->experience_factor);
    return ok && r.ok() && plausible_block(*b);
}

bool plausible_block(const rules::CombatBlock& b) {
    const auto in = [](float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; };
    if (b.level < 1 || b.level > 255) return false;
    for (int v : b.attributes)
        if (v < 0 || v > 20000) return false;
    for (int k = 0; k < rules::kDamageKinds; ++k) {
        const size_t i = size_t(k);
        if (!in(b.damage_min[i], 0, 200000) || !in(b.damage_max[i], b.damage_min[i], 200000)) return false;
        if (!in(b.damage_factor[i], 0, 100) || !in(b.spell_factor[i], 0, 100)) return false;
        if (!in(b.resistance[i], -1000, 1000)) return false;
    }
    if (!in(b.attack, 0, 1e6f) || !in(b.defense, 0, 1e6f)) return false;
    if (!in(b.attack_factor, 0, 100) || !in(b.defense_factor, 0, 100)) return false;
    if (b.max_health < 0 || b.max_health > 5000000) return false;
    if (b.luck < 0 || b.luck > 10000) return false;
    if (!in(b.experience_percent, 0, 1000) || !in(b.experience_factor, 0, 10) || !in(b.critical, 0, 100)) return false;
    if (!in(b.magic_defence, 0, 1e6f)) return false;
    if (b.skills.size() > 64) return false;
    for (const rules::SkillSlot& s : b.skills)
        if (s.level < 0 || s.level > 400) return false;
    return true;
}

bool plausible_strike(const rules::StrikeContext& c) {
    const auto in = [](float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; };
    if (!in(c.event_factor, 0, 10) || !in(c.attack_factor, 0, 10) || !in(c.range_factor, 0, 10)) return false;
    for (float v : c.fixed_damage)
        if (!in(v, 0, 65535)) return false;  // ein Zauber rechnet höchstens 65.534 je Art (HeroArts::spell_damage)
    return true;
}

// --- Host ---

bool HostWorld::Bucket::take(double now) {
    if (last < 0) last = now;
    tokens = (std::min)(capacity, tokens + (now - last) * rate);
    last = now;
    if (tokens < 1.0) return false;
    tokens -= 1.0;
    return true;
}

bool HostWorld::allow(Bucket& total, std::map<uint32_t, Bucket>& at, uint32_t creature, double cap, double rate,
                      double now) {
    auto it = at.find(creature);
    if (it == at.end()) {
        Bucket b;
        b.capacity = b.tokens = cap;
        b.rate = rate;
        it = at.emplace(creature, b).first;
    }
    return it->second.take(now) && total.take(now);
}

void HostWorld::prune(double now) {
    for (auto& kv : members_)
        for (auto* at : {&kv.second.strike_at, &kv.second.effect_at})
            for (auto it = at->begin(); it != at->end();)
                it = it->second.last < now - 10.0 ? at->erase(it) : std::next(it);
}

HostWorld::HostWorld(net::NetHost& host, game::GameSession& s) : host_(host), s_(s) {
    s_.kept().set_network(true);
    game::Combat& cb = s_.combat();
    cb.set_hero_hit_hook([this](uint8_t player, const game::Combat::HeroHit& hit) {
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Hit));
        w.u32(hit.attacker);
        w.u32(uint32_t((std::max)(0, hit.damage)));
        w.u16(uint16_t((std::max)(0, hit.attacker_level)));
        w.u8(uint8_t(hit.weapon_class));
        w.u32(hit.profile);
        w.u8(uint8_t(hit.spell));
        w.u16(uint16_t(hit.hold * 1000.0));
        w.u16(uint16_t((std::min)(hit.knock, 2000.0)));
        host_.send_app(player, w.data(), true);
        ++stats_.hits_sent;
    });
    cb.spells().set_cast_hook([this](const game::CreatureCast& cast) {
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Cast));
        w.u32(cast.creature);
        w.u16(uint16_t(cast.spell));
        w.u16(uint16_t(cast.level));
        w.f32(float(cast.x));
        w.f32(float(cast.y));
        w.u8(uint8_t(cast.floor));
        for (const auto& kv : members_) host_.send_app(kv.first, w.data(), true);
    });
    cb.set_experience_hook([this](uint8_t player, uint32_t xp, uint32_t creature) {
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Experience));
        w.u32(xp);
        w.u32(creature);
        host_.send_app(player, w.data(), true);
        ++stats_.experience_sent;
    });
}

HostWorld::~HostWorld() {
    game::Combat& cb = s_.combat();
    cb.set_hero_hit_hook(nullptr);
    cb.set_experience_hook(nullptr);
    cb.spells().set_cast_hook(nullptr);
    for (const auto& kv : members_) cb.remove_remote_hero(kv.first);
    s_.brain().set_extra_awake({});
    s_.kept().set_network(false);
    if (s_.config().sector_functions) s_.sectors().set_extra_centers({});
}

void HostWorld::receive(double now) {
    for (const net::AppMessage& a : host_.take_app()) {
        net::PacketReader r(a.body);
        const Msg kind = Msg(r.u8());
        if (kind == Msg::Ready) {
            const uint32_t epoch = r.u32();
            const float x = r.f32(), y = r.f32();
            if (!r.ok() || !std::isfinite(x) || !std::isfinite(y)) continue;
            Member& m = members_[a.player];
            m.hero.player = a.player;
            if (m.epoch != epoch) {
                m.epoch = epoch;
                m.known.clear();
                m.loot_known.clear();
                host_.send_app(a.player, {uint8_t(Msg::Reset)}, true);
            }
            m.x = x;
            m.y = y;
        } else if (kind == Msg::Strike) {
            const uint32_t id = r.u32();
            rules::CombatBlock block;
            rules::StrikeContext ctx;
            const auto it = members_.find(a.player);
            if (it == members_.end()) continue;
            if (!read_strike(r, &block, &ctx)) {  // kaputt oder Zahlen über jedem Maß
                ++stats_.strikes_refused;
                continue;
            }
            Member& m = it->second;
            const game::Creature* c = find(s_, id);
            // Geprüft: Maße der Werte, Schlagzahl je Sekunde, Abstand zum Helden des Spielers.
            if (!plausible_block(block) || !plausible_strike(ctx) || !c ||
                !allow(m.strikes, m.strike_at, id, 8, 5, now) || std::hypot(c->x - m.x, c->y - m.y) > kStrikeRange) {
                ++stats_.strikes_refused;
                continue;
            }
            ++stats_.strikes;
            s_.combat().remote_strike(id, block, ctx, a.player);
        } else if (kind == Msg::Block) {
            const auto it = members_.find(a.player);
            rules::CombatBlock block;
            if (it == members_.end()) continue;
            if (!read_hero_block(r, &block)) {
                ++stats_.blocks_refused;
                continue;
            }
            Member& m = it->second;
            m.hero.block = block;
            m.hero.has_block = true;
            m.hero.max_health = (std::max)(1, block.max_health);
            m.block_dirty = true;
            ++stats_.blocks;
        } else if (kind == Msg::Vitals) {
            const auto it = members_.find(a.player);
            const uint8_t flags = r.u8();
            const uint32_t health = r.u32(), max_health = r.u32();
            if (it == members_.end() || !r.ok() || max_health > 5000000u) continue;
            game::Combat::RemoteHero& h = it->second.hero;
            h.max_health = int((std::max)(1u, max_health));
            h.health = int((std::min)(health, max_health));
            h.dead = (flags & 1) != 0 || health == 0;
        } else if (kind == Msg::Effect) {
            const uint32_t id = r.u32();
            const uint8_t what = r.u8();
            game::Combat::ArtEffect e;
            e.amount = r.f32();
            e.dx = r.f32();
            e.dy = r.f32();
            const auto it = members_.find(a.player);
            if (it == members_.end() || !r.ok()) continue;
            Member& m = it->second;
            const game::Creature* c = find(s_, id);
            const bool sane = what >= 1 && what <= 3 && std::isfinite(e.amount) && std::isfinite(e.dx) &&
                              std::isfinite(e.dy) && e.amount >= 0 && std::fabs(e.dx) <= 2 && std::fabs(e.dy) <= 2 &&
                              e.amount <= (what == 1 ? kMaxKnock : kMaxHold);
            if (!sane || !c || !allow(m.effects, m.effect_at, id, 4, 2, now) ||
                std::hypot(c->x - m.x, c->y - m.y) > kStrikeRange) {
                ++stats_.effects_refused;
                continue;
            }
            e.kind = game::Combat::ArtEffect::Kind(what);
            if (s_.combat().apply_art_effect(a.player, id, e))
                ++stats_.effects;
            else
                ++stats_.effects_refused;
        } else if (kind == Msg::Pickup) {
            const uint32_t id = r.u32();
            const auto it = members_.find(a.player);
            if (it != members_.end() && r.ok()) on_pickup(a.player, it->second, id, now);
        }
    }
}

void HostWorld::on_pickup(uint8_t player, Member& m, uint32_t id, double now) {
    net::PacketWriter w;
    w.u8(uint8_t(Msg::ClaimResult));
    w.u32(id);
    interact::LootItem item;
    // Liegt der Gegenstand noch beim Host (Anspruch zu schnell, zu weit weg), bleibt er auch beim Spieler liegen:
    // "weg" sagt der Host nur, wenn er wirklich weg ist.
    const bool lies = loot_ && loot_->ground_item(id) != nullptr;
    Claim result = lies ? Claim::Refused : Claim::Gone;
    if (!loot_ || !m.claims.take(now) || !m.loot_known.count(id)) {
        ++stats_.claims_refused;
    } else if (loot_->hand_over_item(id, m.x, m.y, m.floor, kPickReach, &item)) {
        result = Claim::Granted;
        ++stats_.claims;
    } else {
        ++stats_.claims_refused;  // zu weit weg, kein Gegenstand für Mitspieler oder schon weg (result)
    }
    w.u8(uint8_t(result));
    if (result == Claim::Granted) {
        write_item(w, item);
        m.loot_known.erase(id);
    }
    host_.send_app(player, w.data(), true);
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

// Beute: jeder Gegenstand, den ein Skript oder ein Spieler nicht festhält, liegt bei allen Spielern in Reichweite.
void HostWorld::send_loot(uint8_t player, Member& m) {
    Batch spawns(Msg::LootSpawn), removes(Msg::LootRemove);
    const auto reliable = [&](const std::vector<uint8_t>& b) { host_.send_app(player, b, true); };
    const bool room = host_.pending(player) < 200;
    std::set<uint32_t> present;
    for (const interact::GroundItem& g : loot_->ground_items()) {
        if (g.scripted || g.quest || g.remote) continue;
        const bool known = m.loot_known.count(g.object) != 0;
        if (g.floor != m.floor && !known) continue;
        const double d = std::hypot(g.x - m.x, g.y - m.y);
        if (d > (known ? kDropRange : kShowRange)) continue;
        present.insert(g.object);
        if (known || !room) continue;
        net::PacketWriter w;
        w.u32(g.object);
        w.f32(float(g.x));
        w.f32(float(g.y));
        w.i8(int8_t(g.floor));
        write_item(w, g.item);
        spawns.add(w, reliable);
        m.loot_known.insert(g.object);
    }
    for (auto it = m.loot_known.begin(); it != m.loot_known.end();) {
        if (present.count(*it)) {
            ++it;
            continue;
        }
        net::PacketWriter w;
        w.u32(*it);
        removes.add(w, reliable);
        it = m.loot_known.erase(it);
    }
    spawns.flush(reliable);
    removes.flush(reliable);
}

// Lage, Zustand und Sektoren der Helden der Spieler.
void HostWorld::update_heroes(double now) {
    game::Combat& cb = s_.combat();
    std::vector<std::pair<int, int>> centers;
    std::vector<std::pair<double, double>> awake;
    const std::vector<net::RemotePlayer>& ps = host_.players();
    for (auto& kv : members_) {
        Member& m = kv.second;
        const auto p = std::find_if(ps.begin(), ps.end(), [&](const net::RemotePlayer& q) { return q.id == kv.first; });
        net::HeroNetState st;
        double speed = 0;
        game::Combat::RemoteHero& h = m.hero;
        h.player = kv.first;
        if (p != ps.end()) {
            h.hero_class = p->hero_class;
            if (p->has_state && p->states.sample(now, &st, &speed)) {
                h.hero_class = shown_type(p->hero_class, st);  // her reach follows the form
                m.x = st.x;
                m.y = st.y;
                // NOLINTNEXTLINE(bugprone-signed-char-misuse): Stockwerk ist eine kleine Zahl mit Vorzeichen
                m.floor = st.floor;
                h.moving = st.gait != 0 || speed > 40;
            }
        }
        h.x = m.x;
        h.y = m.y;
        h.floor = m.floor;
        cb.set_remote_hero(h, m.block_dirty);
        m.block_dirty = false;
        centers.emplace_back(game::unit_to_cell(m.x) >> 6, game::unit_to_cell(m.y) >> 6);
        awake.emplace_back(m.x, m.y);
    }
    s_.brain().set_extra_awake(awake);
    extra_sectors_ = 0;
    if (!s_.config().sector_functions) return;
    s_.sectors().set_extra_centers(centers);
    // Die Sektoren um ferne Spieler laden (sonst läuft für sie keine Sektorfunktion, die Darstellung lädt nur um die
    // Kamera des Hosts), höchstens kLoadPerFrame je Bild; ein Zugriff hält sie bei knappem Speicher als zuletzt
    // benutzt.
    int loads = 0;
    for (const auto& c : centers)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int sx = c.first + dx, sy = c.second + dy;
                if (sx < 0 || sy < 0 || sx >= 100 || sy >= 100 || !s_.store().exists(sx, sy)) continue;
                if (!s_.store().loaded(sx, sy)) {
                    if (loads >= kLoadPerFrame) continue;
                    ++loads;
                }
                s_.store().get(sx, sy);
                ++extra_sectors_;
            }
}

void HostWorld::frame(double now) {
    receive(now);
    const auto& ps = host_.players();
    for (auto it = members_.begin(); it != members_.end();) {
        const uint8_t id = it->first;
        const bool there = std::any_of(ps.begin(), ps.end(), [&](const net::RemotePlayer& p) { return p.id == id; });
        if (there) {
            ++it;
        } else {
            s_.combat().remove_remote_hero(id);
            it = members_.erase(it);
        }
    }
    update_heroes(now);
    if (now - last_prune_ >= 5.0) {
        last_prune_ = now;
        prune(now);
    }
    if (now - last_send_ >= kSendEvery) {
        last_send_ = now;
        for (auto& kv : members_) send(kv.first, kv.second);
    }
    if (loot_)
        for (auto& kv : members_)
            if (now - kv.second.loot_sent >= kLootEvery) {
                kv.second.loot_sent = now;
                send_loot(kv.first, kv.second);
            }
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
    s_.combat().set_art_effect_hook([this](uint32_t local, const game::Combat::ArtEffect& e) {
        for (const auto& kv : mirrors_) {
            if (kv.second.local != local) continue;
            net::PacketWriter w;
            w.u8(uint8_t(Msg::Effect));
            w.u32(kv.first);
            w.u8(uint8_t(e.kind));
            w.f32(float(e.amount));
            w.f32(float(e.dx));
            w.f32(float(e.dy));
            client_.send_app(w.data(), true);
            return;
        }
    });
}

void ClientWorld::set_interaction(interact::Interaction* in) {
    loot_ = in;
    if (!loot_) return;
    loot_->set_claim_hook([this](uint32_t remote) {
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Pickup));
        w.u32(remote);
        client_.send_app(w.data(), true);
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
    if (loot_) loot_->remove_all_remote_items();
}

void ClientWorld::detach() {
    s_.combat().set_strike_hook(nullptr);
    s_.combat().set_art_effect_hook(nullptr);
    if (loot_) {
        loot_->set_claim_hook(nullptr);
        loot_->remove_all_remote_items();  // der Host hält sie, bei ihm bleiben sie, dem Spieler gehören sie nicht
        loot_ = nullptr;
    }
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
    const size_t item_types = s_.data().items.size();
    for (const net::AppMessage& a : client_.take_app()) {
        net::PacketReader r(a.body);
        const Msg kind = Msg(r.u8());
        if (kind == Msg::Reset) {
            remove_all();
        } else if (kind == Msg::Hit) {
            game::Combat::HeroHit hit;
            const uint32_t attacker = r.u32();
            hit.damage = int(r.u32());
            hit.attacker_level = r.u16();
            hit.weapon_class = r.u8();
            hit.profile = r.u32();
            hit.spell = r.u8();
            hit.hold = r.u16() / 1000.0;
            hit.knock = (std::min)(double(r.u16()), 2000.0);
            if (!r.ok() || hit.damage > 10000000 || hit.hold > 10.0) continue;
            hit.attacker = local_of(attacker);
            s_.combat().apply_remote_hit(hit);
        } else if (kind == Msg::Cast) {
            game::CreatureCast cast;
            cast.creature = local_of(r.u32());
            cast.spell = r.u16();
            cast.level = r.u16();
            cast.x = r.f32();
            cast.y = r.f32();
            // NOLINTNEXTLINE(bugprone-signed-char-misuse): a floor is a small signed number
            cast.floor = int8_t(r.u8());
            if (r.ok() && cast.creature && cast.level <= 1000) s_.combat().spells().show(cast);
        } else if (kind == Msg::Experience) {
            const uint32_t xp = r.u32(), creature = r.u32();
            if (r.ok()) s_.combat().apply_remote_experience(xp, local_of(creature));
        } else if (kind == Msg::ClaimResult) {
            const uint32_t id = r.u32();
            const Claim result = Claim(r.u8());
            interact::LootItem item;
            if (!r.ok() || !loot_) continue;
            if (result == Claim::Granted) {
                if (read_item(r, &item, item_types)) loot_->finish_claim(id, true, item);
            } else if (result == Claim::Refused) {
                loot_->forget_claim(id);
            } else {
                loot_->finish_claim(id, false, item);
            }
        } else {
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
                    if (!r.ok() || m.type <= 0 || size_t(m.type) >= item_types) break;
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
                } else if (kind == Msg::LootSpawn) {
                    const uint32_t id = r.u32();
                    const float x = r.f32(), y = r.f32();
                    // NOLINTNEXTLINE(bugprone-signed-char-misuse): Stockwerk ist eine kleine Zahl mit Vorzeichen
                    const int floor = r.i8();
                    interact::LootItem item;
                    if (!read_item(r, &item, item_types) || !std::isfinite(x) || !std::isfinite(y)) break;
                    if (loot_) loot_->add_remote_item(id, item, x, y, floor);
                } else if (kind == Msg::LootRemove) {
                    const uint32_t id = r.u32();
                    if (r.ok() && loot_) loot_->remove_remote_item(id);
                } else {
                    break;
                }
            }
        }
    }
}

// Kampfwerte und Leben des eigenen Helden an den Host (er braucht sie, damit Kreaturen ihn angreifen).
void ClientWorld::send_hero(double now) {
    if (now - last_block_check_ >= kBlockCheckEvery) {
        last_block_check_ = now;
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Block));
        rules::CombatBlock block = s_.character().block();
        // The host pays the kills: the potion's share of the base is the same sum as percent of effect 843.
        if (s_.character().potions().mentor > 0) block.experience_percent += 100 * rules::kMentorShare;
        write_hero_block(w, block);
        if (w.data() != block_bytes_ || now - last_block_sent_ >= kBlockResendEvery) {
            block_bytes_ = w.data();
            last_block_sent_ = now;
            client_.send_app(w.data(), true);
        }
    }
    if (now - last_vitals_ >= kVitalsEvery) {
        last_vitals_ = now;
        net::PacketWriter w;
        w.u8(uint8_t(Msg::Vitals));
        const bool dead = s_.combat().hero_dead();
        w.u8(dead ? 1 : 0);
        w.u32(uint32_t((std::max)(0, s_.character().health())));
        w.u32(uint32_t((std::max)(1, s_.character().max_health())));
        client_.send_app(w.data(), false);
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
        last_block_sent_ = -1e9;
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
    send_hero(now);
}

}  // namespace sacred::coop
