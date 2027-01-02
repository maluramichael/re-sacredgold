#include "flow/autosave.h"

#include "platform/os.h"

#include <algorithm>
#include <bitset>
#include <cstdio>
#include <ctime>

#include "core/bytes.h"
#include "flow/fight_music.h"
#include "game/combat.h"
#include "game/savegame.h"
#include "game/session.h"

namespace sacred::flow {

AutosaveConfig effective_config(AutosaveConfig wanted, const AutosaveContext& where) {
    if (where.original_mode || where.autopilot || where.background || where.multiplayer_guest || where.jumped)
        wanted.on = false;
    wanted.slots = std::clamp(wanted.slots, 1, kAutoSaveMaxSlots);
    return wanted;
}

void Autosave::configure(const AutosaveConfig& c) {
    const bool was_on = cfg_.on;
    cfg_ = c;
    cfg_.slots = std::clamp(cfg_.slots, 1, kAutoSaveMaxSlots);
    if (!cfg_.on || !was_on) reset();  // beim Einschalten fängt der Abstand neu an
}

void Autosave::reset() {
    elapsed_ = waited_ = retry_ = 0;
    since_combat_ = 1e9;
    due_ = false;
    wait_ = AutosaveWait::None;
}

void Autosave::saved() {
    elapsed_ = waited_ = retry_ = 0;
    due_ = false;
    wait_ = AutosaveWait::None;
}

void Autosave::failed() {
    retry_ = kAutosaveRetry;
}

double Autosave::seconds_left() const {
    return due_ ? 0.0 : (std::max)(0.0, cfg_.minutes * 60.0 - elapsed_);
}

bool Autosave::update(const AutosaveFrame& f) {
    wait_ = AutosaveWait::None;
    if (!cfg_.on) return false;
    const double dt = std::clamp(f.dt, 0.0, kAutosaveMaxFrame);
    if (f.active) {
        elapsed_ += dt;
        since_combat_ = f.in_combat ? 0.0 : since_combat_ + dt;
        retry_ = (std::max)(0.0, retry_ - dt);
        if (due_) waited_ += dt;
    }
    if (!due_ && elapsed_ >= cfg_.minutes * 60.0) due_ = true;
    // Taste und Menüzeile gelten sofort, auch im Kampf.
    if (f.save_now && f.can_save) return true;
    if (!due_) return false;
    if (!f.active || !f.can_save || retry_ > 0) {
        wait_ = AutosaveWait::Busy;
        return false;
    }
    if (cfg_.wait_combat && waited_ < kAutosaveMaxWait && since_combat_ < kAutosaveCombatQuiet) {
        wait_ = AutosaveWait::Combat;
        return false;
    }
    return true;
}

int Autosave::pick_slot(const std::vector<SaveFileData>& heads, int count, const std::string& hero) {
    count = std::clamp(count, 1, kAutoSaveMaxSlots);
    std::bitset<kOriginalSaveSlots> taken;
    const SaveFileData* oldest_own = nullptr;
    const SaveFileData* oldest_any = nullptr;
    int own = 0;
    for (const SaveFileData& h : heads) {
        if (h.slot < kAutoSaveFirstSlot || h.slot >= kOriginalSaveSlots) continue;
        taken.set(size_t(h.slot));
        const auto older = [&h](const SaveFileData* o) {
            return !o || h.time < o->time || (h.time == o->time && h.slot < o->slot);
        };
        if (older(oldest_any)) oldest_any = &h;
        if (h.hero != hero) continue;
        ++own;
        if (older(oldest_own)) oldest_own = &h;
    }
    if (own >= count) return oldest_own->slot;
    constexpr int kLegacyEnd = kAutoSaveFirstSlot + kAutoSaveMaxSlots;  // 90 to 99, the slots before this were shared
    for (int slot = kLegacyEnd - count; slot < kLegacyEnd; ++slot)
        if (!taken[size_t(slot)]) return slot;
    for (int slot = kAutoSaveFirstSlot; slot < kOriginalSaveSlots; ++slot)
        if (!taken[size_t(slot)]) return slot;
    return (oldest_own ? oldest_own : oldest_any)->slot;
}

std::string hero_key(uint32_t hero_class, bool underworld, const std::string& name) {
    return std::to_string(hero_class) + (underworld ? " u " : " a ") + name;
}

std::vector<SaveFileData> auto_save_heads(const SaveStore& store) {
    std::vector<SaveFileData> heads = store.list();
    for (SaveFileData& h : heads) {
        SaveFileData full;
        if (h.slot < kAutoSaveFirstSlot || !store.read(h.slot, &full)) continue;
        const game::SaveHeader s = game::read_save_header(ByteView(full.state.data(), full.state.size()));
        if (s.valid) h.hero = hero_key(s.hero_class, s.underworld, s.name);
    }
    return heads;
}

std::string Autosave::name_at(int64_t unix_time) {
    const time_t t = time_t(unix_time);
    tm lt = {};
    localtime_s(&lt, &t);
    char b[32];
    std::snprintf(b, sizeof(b), "Autosave %02d:%02d", lt.tm_hour, lt.tm_min);
    return b;
}

bool hero_in_combat(const game::GameSession& s, const FoeSurvey& foes) {
    if (!s.has_combat()) return false;
    const game::Combat& c = s.combat();
    const game::HeroFight& h = c.hero();
    const bool striking = h.phase == game::HeroFight::Phase::Approach || h.phase == game::HeroFight::Phase::Strike;
    return striking || c.time() < h.fight_until || foes.engaged > 0 || foes.top_fighting;
}

}  // namespace sacred::flow
