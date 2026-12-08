#include "game/original_creatures.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>

#include "game/session.h"
#include "gamedata/text.h"

namespace sacred::game {
// Namensschlüssel zum Namen aus CreateNPC 01: "res:<Zahl>" ist die Zahl, "res:<Name>" dessen Hash (Bit 31 beliebig),
// kein Name 0. Andere Namen sagen nichts.
bool same_name(const std::string& name, uint32_t key) {
    if (name.empty() || name == "NON_UNIQUE") return key == 0;
    if (name.size() <= 4 || (name[0] != 'r' && name[0] != 'R') || name.compare(1, 3, "es:") != 0) return true;
    const std::string rest = name.substr(4);
    if (rest.find_first_not_of("0123456789") == std::string::npos)
        return key == uint32_t(std::strtoul(rest.c_str(), nullptr, 10));
    return (key & 0x7FFFFFFFu) == sacred_hash(rest);
}

namespace {

constexpr uint32_t kSightBit = 0x400000;  // Sichtfunktion steht aus (CreateNPC 60, 0x4839E2)

// Bits des Flagworts +0x1F4, die erst im Lauf dazukommen: an den 464 Kreaturen des Startskripts unterscheiden sich
// Stand und frische Sitzung nur darin.
constexpr uint32_t kRunningModeBits = 0x480000;

// Feindliche Seiten, abgelesen an denselben 464 Paaren (2 Ausnahmen); die Tabelle der Seiten (0x9A) ist ungelesen.
bool hostile_side(uint32_t side) {
    return side == 2 || side == 8 || side == 9 || side == 10 || side == 12 || side == 14;
}

bool pairs_with(const Creature& c, const OriginalCreature& o) {
    return c.type == int32_t(o.object.type) && same_name(c.name, o.object.name_key);
}

double distance(const Creature& c, const OriginalCreature& o) {
    return std::hypot(c.x - o.object.x, c.y - o.object.y);
}

// Stellt eine gepaarte Kreatur an die Stelle des Stands; tot geht sie (die Leiche fehlt).
void take_over(Creature& c, const OriginalCreature& o) {
    if (o.health <= 0) {
        c.gone = true;
        return;
    }
    c.x = o.object.x;
    c.y = o.object.y;
    c.floor = o.object.floor;
    if (o.dir_x != 0 || o.dir_y != 0) c.dir_x = o.dir_x, c.dir_y = o.dir_y;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    c.goto_pending = false;
    c.scripted = false;
    // Gefolge eines Stands: die Bits des Flagworts. Nur benannte Kreaturen, weil die Exe die 4 auch Bürgern gibt, die
    // einander folgen (Annahme, den Meister +0x251 liest der Leser noch nicht).
    if (!c.name.empty() && (o.mode & kFollowMask) != 0) {
        c.flags = o.mode & ~kRunningModeBits;
        c.flags_set = true;
        c.hostile = false;
    }
}

int sector_of(double x, double y) {
    return (unit_to_cell(y) >> 6) * 100 + (unit_to_cell(x) >> 6);
}

// Kreaturen des Startskripts: beide Listen in der Reihenfolge ihres Entstehens, gewichtet gepaart (so viele Paare
// wie möglich, bei Wahl die näheren). paired[i] ist der Platz im Stand zu start[i], -1 ohne.
std::vector<int> align(const std::vector<Creature*>& start, const std::vector<OriginalCreature>& saved) {
    const size_t n = start.size(), m = saved.size();
    std::vector<int> paired(n, -1);
    if (!n || !m || n > size_t(1 << 23) / m) return paired;  // höchstens 8 Mio. Felder zu 8 Byte
    constexpr int64_t kPair = 1000000000;
    std::vector<int64_t> best((n + 1) * (m + 1), 0);
    auto at = [&](size_t i, size_t j) -> int64_t& { return best[i * (m + 1) + j]; };
    auto weight = [&](size_t i, size_t j) -> int64_t {
        if (!pairs_with(*start[i], saved[j])) return -1;
        return kPair - int64_t(std::min(distance(*start[i], saved[j]), 1000000.0));
    };
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;) {
            int64_t v = std::max(at(i + 1, j), at(i, j + 1));
            const int64_t w = weight(i, j);
            if (w >= 0) v = std::max(v, w + at(i + 1, j + 1));
            at(i, j) = v;
        }
    for (size_t i = 0, j = 0; i < n && j < m;) {
        const int64_t w = weight(i, j);
        if (w >= 0 && at(i, j) == w + at(i + 1, j + 1))
            paired[i++] = int(j++);
        else if (at(i, j) == at(i + 1, j))
            ++i;
        else
            ++j;
    }
    return paired;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Welchen Dialog eine gepaarte Kreatur führt, sagt die Dialogtabelle des Stands. Steht sie dort nicht, behält sie
// ihren, außer er gehört in der Sitzung nur ihr: geteilte Dialoge führt die Tabelle nur bei einer ihrer Kreaturen,
// einen eigenen immer (an GAME01: alle 21 Kreaturen ohne Eintrag teilen ihren Dialog).
class Dialogs {
public:
    Dialogs(const std::vector<Creature>& session, const std::vector<OriginalQuestState::Dialog>& saved) {
        for (const Creature& c : session)
            if (!c.gone && !c.dialog_name.empty()) ++users_[lower(c.dialog_name)];
        for (const OriginalQuestState::Dialog& d : saved) of_[d.creature] = &d.name;
    }
    void apply(Creature& c, uint32_t saved_id) const {
        if (c.gone || of_.empty()) return;
        const auto it = of_.find(saved_id);
        if (it != of_.end()) {
            if (lower(c.dialog_name) != lower(*it->second)) c.dialog_name = *it->second;
            c.dialog = true;
        } else if (!c.dialog_name.empty()) {
            const auto n = users_.find(lower(c.dialog_name));
            if (n != users_.end() && n->second == 1) c.dialog_name.clear(), c.dialog = false;
        }
    }

private:
    std::map<std::string, int> users_;
    std::map<uint32_t, const std::string*> of_;
};

// Todes- und Sichtfunktion je Kreatur aus dem Stand; je Art gilt der erste Eintrag (0x4A71F0). Ein getöteter oder
// erledigter Eintrag steht nicht mehr darin. Ob die Sicht noch aussteht, sagt Bit 0x400000 des Flagworts (0x59F78F).
class Functions {
public:
    explicit Functions(const OriginalQuestState& q) : valid_(q.functions_valid) {
        for (const OriginalQuestState::Function& f : q.functions) {
            const std::string name = lower(f.name);
            if (name.rfind("see:", 0) == 0)
                sight_.emplace(f.object, f.name.substr(4));
            else if (name.rfind("take:", 0) != 0 && name.rfind("use:", 0) != 0)
                death_.emplace(f.object, f.name);
        }
    }
    void apply(Creature& c, const OriginalCreature& o) const {
        if (!valid_ || c.gone) return;
        const auto d = death_.find(o.object.id);
        const auto s = sight_.find(o.object.id);
        c.death_function = d == death_.end() ? std::string() : d->second;
        c.sight_function = s == sight_.end() ? std::string() : s->second;
        c.sight_pending = !c.sight_function.empty() && (o.mode & kSightBit) != 0;
    }

private:
    bool valid_;
    std::map<uint32_t, std::string> death_, sight_;
};

}  // namespace

void apply_original_creatures(GameSession& s, const OriginalWorld& w, const OriginalQuestState& quests,
                              std::vector<std::string>& notes) {
    if (!w.valid) return;
    const Dialogs dialogs(s.population().creatures(), quests.dialogs);
    const Functions functions(quests);
    const std::vector<OriginalCreature>& saved = w.creatures;
    std::vector<char> used(saved.size(), 0);
    std::vector<Creature*> start, rest;
    for (Creature& c : s.population().creatures())
        if (!c.gone) (c.origin == Origin::Start ? start : rest).push_back(&c);

    const std::vector<int> paired = align(start, saved);
    const size_t found = size_t(std::count_if(paired.begin(), paired.end(), [](int j) { return j >= 0; }));
    // Mods oder andere Skripte: dann lieber alles stehen lassen als die halbe Welt entfernen.
    if (found * 2 < start.size()) {
        notes.push_back("Kreaturen des Stands passen nicht zum Skriptbaum");
        return;
    }
    for (const int j : paired)
        if (j >= 0) used[size_t(j)] = 1;
    size_t gone = 0;
    for (size_t i = 0; i < start.size(); ++i) {
        int j = paired[i];
        // Eine benannte Kreatur außer der Reihe (wiederverwendete Objektkennung) bleibt.
        for (size_t k = 0; j < 0 && k < saved.size() && !start[i]->name.empty(); ++k)
            if (!used[k] && saved[k].object.name_key && pairs_with(*start[i], saved[k])) j = int(k), used[k] = 1;
        if (j >= 0) {
            take_over(*start[i], saved[size_t(j)]);
            dialogs.apply(*start[i], saved[size_t(j)].object.id);
            functions.apply(*start[i], saved[size_t(j)]);
        } else {
            start[i]->gone = true;
        }
        gone += start[i]->gone;
    }

    // Sektorkennungen des Stands auf das Raster.
    const SectorArchive& archive = s.store().archive();
    const std::set<uint32_t> init_ids(w.init_sectors.begin(), w.init_sectors.end());
    const std::set<uint32_t> active_ids(w.active_sectors.begin(), w.active_sectors.end());
    std::set<int> init, active;  // y * 100 + x
    for (uint32_t r = 0; r < archive.count(); ++r) {
        const SectorKey& k = archive.key(r);
        if (init_ids.count(k.id)) init.insert(k.y * 100 + k.x);
        if (active_ids.count(k.id)) active.insert(k.y * 100 + k.x);
    }

    // Init, Enter und Füllungen: die nächsten Paare zuerst, höchstens eine Sektorbreite auseinander.
    const double reach = 64 * kCellUnits;
    std::vector<std::tuple<double, size_t, size_t>> near;
    for (size_t i = 0; i < rest.size(); ++i)
        for (size_t j = 0; j < saved.size(); ++j)
            if (!used[j] && pairs_with(*rest[i], saved[j]) && distance(*rest[i], saved[j]) <= reach)
                near.emplace_back(distance(*rest[i], saved[j]), i, j);
    std::sort(near.begin(), near.end());
    std::vector<char> done(rest.size(), 0);
    for (const auto& [d, i, j] : near) {
        if (done[i] || used[j]) continue;
        done[i] = used[j] = 1;
        take_over(*rest[i], saved[j]);
        dialogs.apply(*rest[i], saved[j].object.id);
        functions.apply(*rest[i], saved[j]);
        gone += rest[i]->gone;
    }
    // Ohne Paar: nur entfernen, wo der Stand die Kreatur haben müsste.
    for (size_t i = 0; i < rest.size(); ++i) {
        Creature& c = *rest[i];
        if (done[i]) continue;
        const int home = c.origin_sy * 100 + c.origin_sx;
        const bool kept = c.origin == Origin::Init                                ? init.count(home) > 0
                          : c.origin == Origin::Enter || c.origin == Origin::Fill ? active.count(home) > 0
                                                                                  : false;
        if (kept) c.gone = true, ++gone;
    }

    // Was der Stand um den Helden sonst noch hat (die Füllungen würfelt jede Seite für sich), kommt dazu.
    size_t added = 0;
    for (size_t j = 0; j < saved.size(); ++j) {
        const OriginalCreature& o = saved[j];
        const int sector = sector_of(o.object.x, o.object.y);
        if (used[j] || o.health <= 0 || !active.count(sector) || !s.types().get(int32_t(o.object.type)).used) continue;
        Creature c;
        c.type = int32_t(o.object.type);
        c.origin = Origin::Fill;
        c.origin_sx = sector % 100;
        c.origin_sy = sector / 100;
        c.hostile = hostile_side(o.side);
        c.flags = o.mode & ~kRunningModeBits;
        c.flags_set = true;
        c.equipment.assign(o.equipment.begin(), o.equipment.end());
        take_over(c, o);
        functions.apply(c, o);
        c.home_x = c.x, c.home_y = c.y, c.home_floor = c.floor;
        s.population().add_creature(std::move(c));
        ++added;
    }
    s.population().compact();
    notes.push_back("Welt: " + std::to_string(gone) + " Kreaturen fort, " + std::to_string(added) +
                    " aus dem Stand dazu");
}

}  // namespace sacred::game
