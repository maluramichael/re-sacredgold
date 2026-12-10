#include "stats_play.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "game/combat.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/types.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

std::string clock_text(double seconds) {
    const int s = int(seconds);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    return buf;
}

// Zeile ohne Fortschrittsbalken: Name links, Wert rechts (ui/achievement_page.h, AchievementRow::right).
AchievementRow plain(std::string title, std::string right, std::string text = std::string(), uint32_t color = 0) {
    AchievementRow r;
    r.title = std::move(title);
    r.text = std::move(text);
    r.right = std::move(right);
    r.color = color;
    return r;
}

// Qualität wie events::ItemFound (hud/hud_text.h): Name und Farbe der Zeile.
std::pair<const char*, uint32_t> quality_of(int q, bool german) {
    if (q >= 15) return {german ? "einzigartig" : "unique", 0xFFFFC040u};
    if (q >= 12) return {german ? "selten" : "rare", 0xFFFFFF40u};
    if (q >= 5) return {german ? "magisch" : "magic", 0xFF6090FFu};
    return {german ? "normal" : "normal", 0xFFFFFFFFu};
}

}  // namespace

void StatsPlay::attach(game::GameSession& s) {
    stats_.attach(s.events());
}

void StatsPlay::update(game::GameSession& s, double dt) {
    const game::CombatStats c = s.has_combat() ? s.combat().stats() : game::CombatStats();
    stats_.frame(dt, c.damage_dealt, c.damage_taken);
}

void StatsPlay::feed(InternalMenu& menu, const game::GameSession& s, bool german) const {
    if (!menu.stats_open()) return;
    const game::SessionCounts& n = stats_.counts();
    const auto de = [german](const char* a, const char* b) { return std::string(german ? a : b); };
    const auto num = [](int64_t v) { return std::to_string(v); };
    std::vector<AchievementRow> rows;
    rows.push_back(plain(de("Spielzeit", "Time played"), clock_text(stats_.seconds())));
    rows.push_back(
        plain(de("Besiegte Gegner", "Enemies slain"), num(n.kills),
              de("davon Bosse ", "bosses ") + num(n.bosses) + de(", Champions ", ", champions ") + num(n.champions)));
    rows.push_back(plain(de("Schaden ausgeteilt", "Damage dealt"), num(n.dealt)));
    rows.push_back(plain(de("Schaden erhalten", "Damage taken"), num(n.taken)));
    rows.push_back(plain(de("Tode", "Deaths"), num(n.deaths)));
    rows.push_back(plain(de("Aufgaben erledigt", "Quests solved"), num(n.quests)));
    rows.push_back(plain(de("Gold erhalten", "Gold gained"), num(n.gold_gained)));
    rows.push_back(plain(de("Gold ausgegeben", "Gold spent"), num(n.gold_spent)));
    rows.push_back(plain(de("Gegenstände aufgehoben", "Items picked up"), num(n.items),
                         de("Beute-Protokoll darunter, neueste zuerst", "loot log below, newest first")));
    for (const game::LootEntry& e : stats_.loot()) {
        std::string name = s.loaded() ? s.data().weapon_name(e.type) : std::string();
        if (name.empty()) name = "#" + std::to_string(e.type);
        const auto q = quality_of(e.quality, german);
        rows.push_back(plain(std::move(name), clock_text(e.at),
                             std::string(q.first) + de(", Stufe ", ", level ") + num(e.level), q.second));
    }
    menu.set_stats(std::move(rows), de("Seit Spielstart oder Laden", "Since this game was started or loaded"));
}

void StatsPlay::draw(Ui& ui, bool german) const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), german ? "Schaden/s %.0f   aus %lld   ein %lld" : "DPS %.0f   out %lld   in %lld",
                  stats_.dps(), static_cast<long long>(stats_.counts().dealt),
                  static_cast<long long>(stats_.counts().taken));
    ui.fill(RectF{4, 4, 240, 18}, 0x90000000u, Anchor::TopLeft);
    TextStyle st = style_font7();
    st.literal = true;
    ui.text(buf, st, 124, 17, TextAlign::Center, 1.0f, Anchor::TopLeft);
}

}  // namespace sacred
