#include "game/achievements.h"

#include <algorithm>
#include <stdexcept>

#include "game/save_io.h"

namespace sacred::game {
namespace {

constexpr uint32_t kAchievementVersion = 1;

int64_t from_kill(const CounterSpec& c, const events::Kill& k, int64_t now) {
    if (!k.by_hero) return now;
    switch (c.kind) {
        case CounterKind::Kills:
            return now + 1;
        case CounterKind::KillsBoss:
            return now + (k.boss ? 1 : 0);
        case CounterKind::KillsChampion:
            return now + (k.champion ? 1 : 0);
        case CounterKind::KillsType:
            return now + (k.creature_type == c.arg ? 1 : 0);
        case CounterKind::KillsLevel:
            return now + (k.level >= c.arg ? 1 : 0);
        default:
            return now;
    }
}

int64_t from_item(const CounterSpec& c, const events::ItemFound& i, int64_t now) {
    if (c.kind == CounterKind::Items) return now + 1;
    if (c.kind == CounterKind::ItemsQuality) return now + (i.quality >= c.arg ? 1 : 0);
    return now;
}

int64_t from_gold(const CounterSpec& c, const events::GoldChanged& g, int64_t now) {
    if (c.kind == CounterKind::GoldGained) return g.after > g.before ? now + int64_t(g.after - g.before) : now;
    if (c.kind == CounterKind::GoldHeld) return std::max<int64_t>(now, g.after);
    return now;
}

}  // namespace

Achievements::Achievements(events::Bus& bus) : bus_(bus) {
    sub_ = bus_.subscribe([this](const events::Event& e) { on_event(e); });
}

Achievements::~Achievements() {
    bus_.unsubscribe(sub_);
}

int64_t Achievements::value(const std::string& id) const {
    const auto it = state_.value.find(id);
    return it == state_.value.end() ? 0 : it->second;
}

size_t Achievements::unlocked_count() const {
    return size_t(
        std::count_if(defs_.begin(), defs_.end(), [this](const AchievementDef& d) { return unlocked(d.id); }));
}

bool Achievements::empty() const {
    return state_.value.empty() && state_.unlocked.empty() && state_.quests.empty() && state_.regions.empty();
}

void Achievements::on_event(const events::Event& e) {
    if (!active_) return;
    note_sets(e);
    for (const AchievementDef& d : defs_) count(d, e);
}

void Achievements::note_sets(const events::Event& e) {
    if (const events::QuestSolved* q = std::get_if<events::QuestSolved>(&e)) state_.quests.insert(q->quest);
    if (const events::RegionEntered* r = std::get_if<events::RegionEntered>(&e)) state_.regions.insert(r->region);
}

int64_t Achievements::next_value(const AchievementDef& d, const events::Event& e, int64_t now) const {
    const CounterSpec& c = d.spec;
    if (const events::Kill* k = std::get_if<events::Kill>(&e)) return from_kill(c, *k, now);
    if (const events::ItemFound* i = std::get_if<events::ItemFound>(&e)) return from_item(c, *i, now);
    if (const events::GoldChanged* g = std::get_if<events::GoldChanged>(&e)) return from_gold(c, *g, now);
    if (std::holds_alternative<events::HeroDeath>(e)) return c.kind == CounterKind::HeroDeaths ? now + 1 : now;
    if (const events::LevelUp* l = std::get_if<events::LevelUp>(&e))
        return c.kind == CounterKind::Level ? std::max<int64_t>(now, l->level) : now;
    if (std::holds_alternative<events::QuestSolved>(e))
        return c.kind == CounterKind::Quests ? int64_t(state_.quests.size()) : now;
    if (std::holds_alternative<events::RegionEntered>(e))
        return c.kind == CounterKind::Regions ? int64_t(state_.regions.size()) : now;
    return now;
}

void Achievements::count(const AchievementDef& d, const events::Event& e) {
    const int64_t now = value(d.id);
    const int64_t next = next_value(d, e, now);
    if (next == now) return;
    state_.value[d.id] = next;
    if (next < d.target || !state_.unlocked.insert(d.id).second) return;
    if (on_unlock_) on_unlock_(d);
}

SaveSection Achievements::section() const {
    SaveWriter w;
    w.u32(kAchievementVersion);
    w.count(state_.value.size());
    for (const auto& kv : state_.value) {
        w.str(kv.first);
        w.i64(kv.second);
    }
    w.count(state_.unlocked.size());
    for (const std::string& id : state_.unlocked) w.str(id);
    w.count(state_.quests.size());
    for (const int32_t q : state_.quests) w.i32(q);
    w.count(state_.regions.size());
    for (const int32_t r : state_.regions) w.i32(r);
    SaveSection out;
    out.tag = kAchievementSaveTag;
    out.data = w.take();
    return out;
}

Achievements::Stage Achievements::read(ByteView body) {
    Stage st;
    if (!body.data) return st;  // Stand ohne den Abschnitt: noch nichts erreicht
    SaveReader r(body);
    if (r.u32() != kAchievementVersion) throw std::runtime_error("Erfolge im Spielstand: unbekannte Fassung");
    for (size_t i = r.count(12); i > 0; --i) {
        std::string id = r.str();
        st.value[id] = r.i64();
    }
    for (size_t i = r.count(4); i > 0; --i) st.unlocked.insert(r.str());
    for (size_t i = r.count(4); i > 0; --i) st.quests.insert(r.i32());
    for (size_t i = r.count(4); i > 0; --i) st.regions.insert(r.i32());
    r.expect_end();
    return st;
}

}  // namespace sacred::game
