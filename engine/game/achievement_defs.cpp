#include "game/achievement_defs.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <exception>

#include "assets/vfs.h"
#include "core/file.h"
#include "core/log.h"

namespace sacred::game {
namespace {

struct CounterName {
    const char* name;
    CounterKind kind;
    bool takes_arg;
};

constexpr CounterName kCounters[] = {
    {"kills", CounterKind::Kills, false},
    {"kills_boss", CounterKind::KillsBoss, false},
    {"kills_champion", CounterKind::KillsChampion, false},
    {"kills_type", CounterKind::KillsType, true},
    {"kills_level", CounterKind::KillsLevel, true},
    {"hero_deaths", CounterKind::HeroDeaths, false},
    {"level", CounterKind::Level, false},
    {"quests", CounterKind::Quests, false},
    {"items", CounterKind::Items, false},
    {"items_quality", CounterKind::ItemsQuality, true},
    {"regions", CounterKind::Regions, false},
    {"gold_gained", CounterKind::GoldGained, false},
    {"gold_held", CounterKind::GoldHeld, false},
};

// Eine Zeile der Tabelle des eingebauten Satzes.
struct Row {
    const char* id;
    const char* title_en;
    const char* title_de;
    const char* text_en;
    const char* text_de;
    const char* counter;
    int64_t target;
};

// Eigene Ideen, Namen und Texte selbst geschrieben. Die Schwellen sind Annahmen und wollen am Spiel eingestellt werden.
constexpr Row kBuiltin[] = {
    {"first_blood", "First blood", "Erstes Blut", "Defeat a creature.", "Besiege eine Kreatur.", "kills", 1},
    {"hunter", "Hunter", "Jäger", "Defeat 50 creatures.", "Besiege 50 Kreaturen.", "kills", 50},
    {"slayer", "Slayer", "Schlächter", "Defeat 250 creatures.", "Besiege 250 Kreaturen.", "kills", 250},
    {"exterminator", "Exterminator", "Vernichter", "Defeat 1,000 creatures.", "Besiege 1.000 Kreaturen.", "kills",
     1000},
    {"legion_breaker", "Legion breaker", "Legionsbrecher", "Defeat 3,000 creatures.", "Besiege 3.000 Kreaturen.",
     "kills", 3000},
    {"champion_hunter", "Champion hunter", "Championjäger", "Defeat a champion.", "Besiege einen Champion.",
     "kills_champion", 1},
    {"champion_slayer", "Champion slayer", "Championbezwinger", "Defeat 10 champions.", "Besiege 10 Champions.",
     "kills_champion", 10},
    {"boss_killer", "Boss killer", "Bossbezwinger", "Defeat a boss.", "Besiege einen Boss.", "kills_boss", 1},
    {"boss_hunter", "Boss hunter", "Bossjäger", "Defeat 5 bosses.", "Besiege 5 Bosse.", "kills_boss", 5},
    {"against_the_strong", "Against the strong", "Gegen die Starken", "Defeat 20 creatures of level 20 or higher.",
     "Besiege 20 Kreaturen ab Stufe 20.", "kills_level:20", 20},
    {"first_fall", "First fall", "Erster Sturz", "Die once.", "Stirb einmal.", "hero_deaths", 1},
    {"phoenix", "Phoenix", "Phönix", "Die 10 times and get up again.", "Stirb 10 Mal und steh wieder auf.",
     "hero_deaths", 10},
    {"growing", "Growing", "Auf dem Weg", "Reach level 5.", "Erreiche Stufe 5.", "level", 5},
    {"seasoned", "Seasoned", "Erprobt", "Reach level 10.", "Erreiche Stufe 10.", "level", 10},
    {"hardened", "Hardened", "Gestählt", "Reach level 25.", "Erreiche Stufe 25.", "level", 25},
    {"hero_of_ancaria", "Hero of Ancaria", "Held von Ancaria", "Reach level 50.", "Erreiche Stufe 50.", "level", 50},
    {"legend", "Legend", "Legende", "Reach level 100.", "Erreiche Stufe 100.", "level", 100},
    {"helping_hand", "Helping hand", "Helfende Hand", "Solve a quest.", "Erledige eine Quest.", "quests", 1},
    {"errand_runner", "Errand runner", "Botengänger", "Solve 5 quests.", "Erledige 5 Quests.", "quests", 5},
    {"hero_for_hire", "Hero for hire", "Held im Dienst", "Solve 20 quests.", "Erledige 20 Quests.", "quests", 20},
    {"first_find", "First find", "Erster Fund", "Pick up an item.", "Hebe einen Gegenstand auf.", "items", 1},
    {"magpie", "Magpie", "Elster", "Pick up 100 items.", "Hebe 100 Gegenstände auf.", "items", 100},
    {"magic_touch", "Magic touch", "Magische Funde", "Pick up 10 magic items.", "Hebe 10 magische Gegenstände auf.",
     "items_quality:5", 10},
    {"fine_find", "Fine find", "Feiner Fund", "Pick up an item of high quality.",
     "Hebe einen Gegenstand hoher Qualität auf.", "items_quality:12", 1},
    {"unique_find", "Unique find", "Einzigartiger Fund", "Pick up a golden item.",
     "Hebe einen goldenen Gegenstand auf.", "items_quality:15", 1},
    {"explorer", "Explorer", "Entdecker", "Enter 3 regions.", "Betritt 3 Regionen.", "regions", 3},
    {"world_traveller", "World traveller", "Weltreisender", "Enter 10 regions.", "Betritt 10 Regionen.", "regions", 10},
    {"pocket_money", "Pocket money", "Taschengeld", "Collect 1,000 gold.", "Sammle 1.000 Gold.", "gold_gained", 1000},
    {"wealthy", "Wealthy", "Wohlhabend", "Collect 100,000 gold.", "Sammle 100.000 Gold.", "gold_gained", 100000},
    {"dragons_hoard", "Dragon's hoard", "Drachenhort", "Carry 50,000 gold at once.", "Trage 50.000 Gold auf einmal.",
     "gold_held", 50000},
};

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Ganze, nicht negative Zahl ohne Reste; false bei allem anderen.
bool parse_number(const std::string& s, int64_t* out) {
    if (s.empty() || s.size() > 12) return false;
    int64_t v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    *out = v;
    return true;
}

// Ein Abschnitt, wie er gelesen wird, bevor er geprüft ist.
struct Draft {
    bool open = false;
    AchievementDef def;
    bool target_set = false;
    bool target_bad = false;
};

void set_field(Draft& d, const std::string& key, const std::string& value) {
    AchievementDef& a = d.def;
    if (key == "title") {
        a.title.en = value;
    } else if (key == "title_de") {
        a.title.de = value;
    } else if (key == "text") {
        a.text.en = value;
    } else if (key == "text_de") {
        a.text.de = value;
    } else if (key == "counter") {
        a.counter = lower(value);
    } else if (key == "reward") {
        a.reward = value;
    } else if (key == "target") {
        int64_t n = 0;
        d.target_set = true;
        d.target_bad = !parse_number(value, &n) || n < 1 || n > kMaxTarget;
        if (!d.target_bad) a.target = n;
    }
}

// Prüft den Abschnitt und hängt ihn an, wenn er taugt.
void finish(Draft& d, std::vector<AchievementDef>* out) {
    if (d.open && d.target_set && !d.target_bad && parse_counter(d.def.counter, &d.def.spec)) {
        if (d.def.title.en.empty()) d.def.title.en = d.def.title.de.empty() ? d.def.id : d.def.title.de;
        if (d.def.text.en.empty()) d.def.text.en = d.def.text.de;
        out->push_back(d.def);
    }
    d = Draft();
}

bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    return std::all_of(id.begin(), id.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.';
    });
}

}  // namespace

bool parse_counter(const std::string& text, CounterSpec* out) {
    const size_t colon = text.find(':');
    const std::string name = text.substr(0, colon);
    for (const CounterName& c : kCounters) {
        if (name != c.name) continue;
        CounterSpec s;
        s.kind = c.kind;
        if (c.takes_arg != (colon != std::string::npos)) return false;
        if (c.takes_arg) {
            int64_t n = 0;
            if (!parse_number(text.substr(colon + 1), &n) || n > 1000000) return false;
            s.arg = int(n);
        }
        if (s.kind == CounterKind::ItemsQuality && s.arg > 15) return false;
        *out = s;
        return true;
    }
    return false;
}

const std::vector<AchievementDef>& builtin_achievements() {
    static const std::vector<AchievementDef> list = [] {
        std::vector<AchievementDef> v;
        for (const Row& r : kBuiltin) {
            AchievementDef d;
            d.id = r.id;
            d.title = {r.title_en, r.title_de};
            d.text = {r.text_en, r.text_de};
            d.counter = r.counter;
            parse_counter(d.counter, &d.spec);
            d.target = r.target;
            v.push_back(std::move(d));
        }
        return v;
    }();
    return list;
}

std::vector<AchievementDef> parse_achievement_ini(const std::string& text) {
    std::vector<AchievementDef> out;
    Draft draft;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            finish(draft, &out);
            const std::string id = trim(line.substr(1, line.size() - 2));
            if (valid_id(id)) {
                draft.open = true;
                draft.def.id = id;
            }
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || !draft.open) continue;
        set_field(draft, lower(trim(line.substr(0, eq))), trim(line.substr(eq + 1)));
    }
    finish(draft, &out);
    return out;
}

void merge_achievements(std::vector<AchievementDef>& base, const std::vector<AchievementDef>& over) {
    for (const AchievementDef& d : over) {
        const auto same = std::find_if(base.begin(), base.end(), [&](const AchievementDef& b) { return b.id == d.id; });
        if (same != base.end())
            *same = d;
        else
            base.push_back(d);
    }
}

std::vector<AchievementDef> load_achievement_defs(const Vfs& vfs) {
    std::vector<AchievementDef> defs = builtin_achievements();
    // find_all nennt die wichtigste Fundstelle zuerst; von unten nach oben gelegt gewinnt sie.
    const std::vector<std::string> files = vfs.find_all("achievements.ini");
    for (auto it = files.rbegin(); it != files.rend(); ++it) {
        try {
            const std::vector<uint8_t> bytes = read_file(*it);
            const std::vector<AchievementDef> add = parse_achievement_ini(std::string(bytes.begin(), bytes.end()));
            merge_achievements(defs, add);
            log_line("Erfolge: %zu aus %s", add.size(), it->c_str());
        } catch (const std::exception& e) {
            log_line("Erfolge: %s nicht gelesen (%s)", it->c_str(), e.what());
        }
    }
    return defs;
}

}  // namespace sacred::game
