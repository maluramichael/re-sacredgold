#include "achievement_play.h"

#include <ctime>

#include "assets/vfs.h"
#include "core/log.h"
#include "game/achievements.h"
#include "game/hero_character.h"
#include "game/session.h"

namespace sacred {

void AchievementPlay::attach(game::GameSession& s, const Vfs& vfs, const std::string& ini_path) {
    toasts_.clear();
    stats_.attach(s);
    account_path_ = game::account_path(ini_path);
    game::load_account(account_path_, &account_);
    s.achievements().set_definitions(game::load_achievement_defs(vfs));
    s.achievements().set_on_unlock([this, &s](const game::AchievementDef& d) { unlocked(s, d); });
}

void AchievementPlay::reset() {
    toasts_.clear();
    meter_ = false;
}

void AchievementPlay::update(game::GameSession& s, const UiSettings& settings, const AchievementContext& where) {
    where_ = where;
    const bool on = game::achievements_active(settings.achievements, where.original_mode) && !where.multiplayer;
    s.achievements().set_active(on);
    stats_.update(s, where.dt);
    meter_ = settings.damage_meter && !where.original_mode;
}

// Ein Erfolg ist erreicht: Toast, und ins Konto, wenn es hier schreiben darf.
void AchievementPlay::unlocked(const game::GameSession& s, const game::AchievementDef& def) {
    hud::Toast t;
    t.heading = where_.german ? "Erfolg freigeschaltet" : "Achievement unlocked";
    t.title = def.title.pick(where_.german);
    t.text = def.text.pick(where_.german);
    toasts_.push(std::move(t));
    log_line("Erfolg: %s", def.id.c_str());
    if (!where_.persist || s.cheated()) return;
    game::AccountEntry e;
    e.id = def.id;
    e.hero = s.has_character() ? s.character().name() : std::string();
    e.level = s.has_character() ? s.character().level() : 0;
    e.time = int64_t(std::time(nullptr));
    if (account_.add(e) && !game::save_account(account_path_, account_))
        log_line("Erfolge: %s nicht geschrieben", account_path_.c_str());
}

void AchievementPlay::feed(InternalMenu& menu, const game::GameSession& s) const {
    stats_.feed(menu, s, where_.german);
    if (!menu.achievements_open()) return;
    const game::Achievements& ach = s.achievements();
    std::vector<AchievementRow> rows;
    for (const game::AchievementDef& d : ach.definitions()) {
        AchievementRow r;
        r.title = d.title.pick(where_.german);
        r.text = d.text.pick(where_.german);
        r.value = ach.value(d.id);
        r.target = d.target;
        r.unlocked = ach.unlocked(d.id);
        r.account = !r.unlocked && account_.has(d.id);
        rows.push_back(std::move(r));
    }
    const std::string count = std::to_string(ach.unlocked_count()) + (where_.german ? " von " : " of ") +
                              std::to_string(ach.definitions().size()) + (where_.german ? " erreicht" : " unlocked");
    std::string note = count;
    if (!ach.active())
        note += where_.german ? ", zählt gerade nicht (Original-Modus, Mehrspieler oder abgeschaltet)"
                              : ", not counting now (original mode, multiplayer or switched off)";
    menu.set_achievements(std::move(rows), note);
}

}  // namespace sacred
