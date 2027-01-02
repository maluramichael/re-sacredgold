// Skriptbefehle, die Klickflächen, den Helden oder Variablen brauchen (docs/module-script.md "Gegenstände,
// Belohnungen und Karte"): MouseEvent (94), MachVersteck (140) mit den Plätzen aus AddPoolPos (108), Gewinn (125),
// GiveStat (138), GiveSkill (139). Dazu das Klicken und Auslösen der Klickflächen.
#include <algorithm>
#include <cctype>
#include <cmath>

#include "core/log.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "interact/ground_pose.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

namespace sacred::interact {
namespace {

using script::CallContext;
using script::Operand;
using script::Record;

constexpr int kEventUses = 16000;  // ohne 66
constexpr double kEventRange = 300.0;
constexpr double kRewardAhead = 40.0;
// Tabelle 0x95DCB0: Schritt der acht Richtungen, Sektor 0 nach Westen, im Uhrzeigersinn.
constexpr int kNeighbours[8][2] = {{-1, 0}, {-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}};

std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

bool boxed(const MouseEventEntry& e) {
    return e.box[0] != 0 || e.box[2] != 0;  // 0x62CF8D: erste oder dritte Zahl
}

}  // namespace

uint64_t Interaction::event_key(const game::CellPos& c) {
    return (uint64_t(uint32_t(c.floor)) << 32) | (uint64_t(uint32_t(c.y) & 0xFFFF) << 16) | (uint32_t(c.x) & 0xFFFF);
}

const MouseEventEntry* Interaction::event_at(const game::CellPos& c) const {
    const auto it = events_.find(event_key(c));
    return it == events_.end() || boxed(it->second) ? nullptr : &it->second;
}

const MouseEventEntry* Interaction::boxed_event_at(const game::View& v, double sx, double sy) const {
    // Ein Rechteck gibt es nur an Zellen des Bodens (0x62CF4C): ab dem Bildpunkt der Zelle (x0, y0) bis (x1, y1).
    const MouseEventEntry* best = nullptr;
    double best_d = 1e30;
    for (const auto& kv : events_) {
        const MouseEventEntry& e = kv.second;
        if (e.cell.floor != 0 || !boxed(e)) continue;
        const double ux = game::cell_center_units(e.cell.x), uy = game::cell_center_units(e.cell.y);
        const double px = v.screen_x(game::units_to_px_x(ux, uy)), py = v.screen_y(game::units_to_px_y(ux, uy));
        const double x0 = px + e.box[0] * v.zoom, x1 = px + e.box[2] * v.zoom;
        const double y0 = py + e.box[1] * v.zoom, y1 = py + e.box[3] * v.zoom;
        if (sx < x0 || sx > x1 || sy < y0 || sy > y1) continue;
        const double d = std::hypot(sx - (x0 + x1) * 0.5, sy - (y0 + y1) * 0.5);
        if (d < best_d) {
            best_d = d;
            best = &e;
        }
    }
    return best;
}

void Interaction::shift_to_walkable(const game::CellPos& cell, double& ux, double& uy) {
    if (s_.terrain().walkable(cell.x, cell.y, cell.floor)) return;
    const game::Hero& h = s_.game().hero();
    const game::CellPos to = free_neighbour(cell, double(h.cell_x() - cell.x), double(h.cell_y() - cell.y));
    if (to == cell) return;
    ux = game::cell_center_units(to.x);
    uy = game::cell_center_units(to.y);
}

game::CellPos Interaction::free_neighbour(const game::CellPos& cell, double dx, double dy) {
    // 0x611620: Von der Zelle aus die acht Nachbarn der Reihe nach, zuerst die Richtung (dx, dy) (Sektor des Winkels
    // mal 4/pi), dann abwechselnd eins weiter, zwei zurück, drei vor ... (Tabelle 0x95DCB0, acht Versuche).
    const double angle = std::atan2(dy, dx);
    int dir = int((angle + 3.14159265358979323846 + 0.39269909262657166) * 1.2732395447351628) & 7;
    for (int i = 0; i < 8; ++i) {
        const game::CellPos to{cell.x + kNeighbours[dir][0], cell.y + kNeighbours[dir][1], cell.floor};
        if (s_.terrain().walkable(to.x, to.y, to.floor)) return to;
        dir = (dir + ((i + 1) % 2 ? i + 1 : -(i + 1))) & 7;
    }
    return cell;
}

void Interaction::throw_down(const LootItem& item, double x, double y) {
    const game::Hero& h = s_.game().hero();
    const game::CellPos at{h.cell_x(), h.cell_y(), h.floor};
    const game::CellPos to = free_neighbour(at, x - h.x, y - h.y);
    const double px = to == at ? h.x : game::cell_center_units(to.x);
    const double py = to == at ? h.y : game::cell_center_units(to.y);
    rules::Random r(uint32_t(s_.time() * 1000.0) + uint32_t(ground_.size()) * 7919u + 5u);
    add_ground_item(item, px, py, h.floor,
                    thrown_rest_angles(item.type, s_.terrain().stand_height(px, py, h.floor), r));
}

bool Interaction::click_event(const game::CellPos& cell) {
    const auto it = events_.find(event_key(cell));
    if (window_.open || it == events_.end()) return false;
    const MouseEventEntry e = it->second;
    close_portals();
    action_ = ActionKind::None;
    end_trade();
    end_master();
    // 0x53B7A6: näher als zwei Zellen sofort, sonst zum Punkt der Zelle, bei einem Rechteck um 3/2 von y1 verschoben.
    const game::Hero& h = s_.game().hero();
    double px = game::cell_center_units(e.cell.x), py = game::cell_center_units(e.cell.y);
    if (e.box[1] != 0 || e.box[3] != 0) {
        const double shift = std::floor(3.0 * e.box[3] / 2.0);
        px += shift;
        py += shift;
    }
    const double cells = std::hypot(double(h.cell_x() - e.cell.x), double(h.cell_y() - e.cell.y));
    if (h.floor == e.cell.floor && std::floor(cells + 0.5) < 2) {
        s_.game().stop();
        run_event(it->first);
        return true;
    }
    // Liegt der Punkt auf einer gesperrten Zelle, geht der Befehl zu einer begehbaren Nachbarzelle (0x611620).
    shift_to_walkable(e.cell, px, py);
    const bool walking = walk_near(px, py, e.cell.floor);
    log_line("Klickfläche %d,%d Ebene %d: %s", e.cell.x, e.cell.y, e.cell.floor, walking ? "Weg" : "kein Weg");
    if (!walking && hero_distance(px, py) <= kEventRange) {
        // Ein Weg zum gesperrten Punkt fehlt, der Held steht aber schon in der Reichweite, in der die Funktion am Ziel
        // läuft (walk_to_event): Luft-Element, rundum gesperrt, 240 Einheiten vom Helden.
        s_.game().stop();
        run_event(it->first);
        return true;
    }
    if (!walking) return false;
    action_ = ActionKind::Event;
    event_target_ = it->first;
    return true;
}

bool Interaction::click_event_at(const game::View& v, double sx, double sy, const game::CellPos* cell) {
    if (const MouseEventEntry* e = boxed_event_at(v, sx, sy)) return click_event(e->cell);
    if (cell) {
        const game::CellPos pointed{cell->x, cell->y, s_.game().hero().floor};
        if (event_at(pointed)) return click_event(pointed);
    }
    // Die Exe liest die Fläche an der Zelle unter dem Zeiger ohne Prüfung auf Begehbarkeit (0x617A20 bis 0x617A5F, nur
    // Klickbit 0x80). screen_to_cell kennt nur begehbare Zellen: Flächen auf gesperrten Zellen (Luft-Element, Quest 61)
    // erkennen wir am Bildpunkt der Zelle selbst, innerhalb ihrer Raute von 48 mal 24 Pixeln.
    const MouseEventEntry* best = nullptr;
    double best_d = 1.0;
    const int floor = s_.game().hero().floor;
    // Nur Zellen, die screen_to_cell für diesen Bildpunkt ohnehin liest: das Terrain lädt fehlende Sektoren nach, eine
    // Prüfung ferner Flächen änderte die geladenen Sektoren und damit den Spielverlauf.
    double ux = 0, uy = 0;
    game::px_to_units(v.world_x(sx), v.world_y(sy), ux, uy);
    const int c0x = game::unit_to_cell(ux), c0y = game::unit_to_cell(uy);
    for (const auto& kv : events_) {
        const MouseEventEntry& e = kv.second;
        const int dx = e.cell.x - c0x, dy = e.cell.y - c0y;
        if (std::abs(dx - dy) > 2 || dx < -12 || dx > 15) continue;
        if (e.cell.floor != floor || boxed(e) || s_.terrain().walkable(e.cell.x, e.cell.y, floor)) continue;
        double px = 0, py = 0;
        game::cell_to_screen(s_.terrain(), v, e.cell.x, e.cell.y, floor, px, py);
        const double d = std::fabs(sx - px) / (48.0 * v.zoom) + std::fabs(sy - py) / (24.0 * v.zoom);
        if (d <= best_d) {
            best_d = d;
            best = &e;
        }
    }
    return best && click_event(best->cell);
}

void Interaction::walk_to_event() {
    // Am Ziel läuft die Funktion (0x53BA29). Die Exe verlangt einen geraden Weg zum Punkt, hier genügt die Nähe.
    if (s_.game().hero().gait != game::Gait::Stand) return;
    if (hero_distance(goal_x_, goal_y_) <= kEventRange) {
        action_ = ActionKind::None;
        run_event(event_target_);
    } else if (!continue_walk()) {
        action_ = ActionKind::None;
    }
}

void Interaction::run_event(uint64_t key) {
    const auto it = events_.find(key);
    if (it == events_.end()) return;
    const std::string function = it->second.function;
    if (it->second.uses < kEventUses) {
        --it->second.uses;
        if (it->second.uses <= 0) events_.erase(it);
    }
    ++stats_.events;
    if (!function.empty()) s_.interpreter().run_function(function);
}

void Interaction::add_mouse_event(MouseEventEntry e) {
    events_.emplace(event_key(e.cell), std::move(e));  // der erste an einer Zelle bleibt (0x4AB160)
}

bool Interaction::item_record(const Record& r, const CallContext& ctx) {
    script::Interpreter& it = s_.interpreter();
    switch (r.op) {
        case 94: {  // MouseEvent (0x4A6950): 04 Zelle, 1D/1E Text, 41 Funktion, 0C 0D Rechteck, 10/0F, 66
            MouseEventEntry e;
            e.uses = kEventUses;
            bool cell = false;
            for (const Operand& o : r.operands) {
                if (o.tag == 0x04) {
                    const script::ScriptPosition p = it.position(o);
                    cell = p.valid && p.x >= 0 && p.y >= 0 && p.layer >= 0;
                    e.cell = game::CellPos{p.x, p.y, p.layer};
                } else if (o.tag == 0x1D) {
                    e.text = "res:" + std::to_string(o.v[0]);
                } else if (o.tag == 0x1E) {
                    e.text = o.s;
                } else if (o.tag == 0x41) {
                    e.function = o.s;
                } else if (o.tag == 0x0C) {
                    e.box[0] = o.v[0];
                    e.box[1] = o.v[1];
                } else if (o.tag == 0x0D) {
                    e.box[2] = o.v[0];
                    e.box[3] = o.v[1];
                } else if (o.tag == 0x10) {
                    e.flags = 1;
                } else if (o.tag == 0x0F) {
                    e.flags = 2;
                } else if (o.tag == 0x66) {
                    e.uses = 1;
                }
            }
            if (!cell || (e.function.empty() && e.text.empty())) return false;
            const size_t before = events_.size();
            add_mouse_event(std::move(e));
            return events_.size() > before;
        }
        case 140: {  // MachVersteck (0x4B0C00): Text, Pool, Funktion, Zählervariable; 0B Zahl statt der Variable
            std::vector<std::string> names;
            for (const Operand& o : r.operands)
                if (o.tag == 0x01 || o.tag == 0x1D || o.tag == 0x1E) names.push_back(o.s);
            if (names.size() < 3) return false;
            int32_t count = 0;
            if (const Operand* n = r.find(0x0B))
                count = it.number(*n);
            else if (names.size() > 3)
                it.get_var(names[3], count);
            // Die Orte liegen in den Pools des Interpreters (AddPoolPos, script/pools.cpp); ein Zug nimmt den Ort
            // heraus.
            std::vector<script::Interpreter::PoolEntry> pools = it.pools();
            const std::string wanted = lower(names[1]);
            std::vector<size_t> found;
            for (size_t i = 0; i < pools.size(); ++i)
                if (pools[i].kind == 2 && lower(pools[i].name) == wanted) found.push_back(i);
            bool made = false;
            // Eigener Zufall aus Startwert und Zahl der Flächen, damit der des Hosts (Blickrichtungen, Füllungen)
            // nicht verschoben wird.
            rules::Random rnd(s_.config().seed * 7919u + uint32_t(events_.size()) + 1u);
            std::vector<size_t> taken;
            for (; count > 0 && !found.empty(); --count) {
                const size_t k = size_t(rnd.below(int(std::min(found.size(), size_t(100)))));
                const script::Interpreter::PoolEntry& place = pools[found[k]];
                MouseEventEntry e;
                e.cell = game::CellPos{place.v[0], place.v[1], std::max(0, place.v[2])};
                e.text = names[0];
                e.function = names[2];
                e.flags = 2;
                e.uses = 1;
                taken.push_back(found[k]);
                found.erase(found.begin() + std::ptrdiff_t(k));
                add_mouse_event(std::move(e));
                made = true;
            }
            std::sort(taken.begin(), taken.end());
            for (size_t i = taken.size(); i-- > 0;) pools.erase(pools.begin() + std::ptrdiff_t(taken[i]));
            if (made) it.set_pools(std::move(pools));
            return made;
        }
        case 125: {  // Gewinn (0x4AC940): bis zu drei Zahlen (0B, 9F) Art, Wert, Stufe 0..5
            int32_t v[3] = {0, 0, 0};
            int k = 0;
            for (const Operand& o : r.operands)
                if ((o.tag == 0x0B || o.tag == 0x9F) && k < 3) v[k++] = it.number(o);
            // Nicht in der Funktion einer erledigten Quest.
            if (!k || !s_.has_combat() || (ctx.quest >= 0 && (it.quest_flags(ctx.quest) & script::kQuestFinished)))
                return false;
            return reward(v[0], v[1], std::clamp(v[2], 0, 5));
        }
        case 138:    // GiveStat (0x4B0790): n freie Attributpunkte (0x580E90(7))
        case 139: {  // GiveSkill (0x4B0970): n freie Fertigkeitspunkte (+0x3EA)
            const Operand* n = r.find_last(0x0B);
            const int points = n ? it.number(*n) : 0;
            if (points <= 0 || !s_.has_character()) return false;
            s_.character().add_points(r.op == 138 ? points : 0, r.op == 139 ? points : 0);
            return true;
        }
        default:
            return false;
    }
}

namespace {

constexpr int kItemWorth[6] = {50, 100, 80, 200, 500, 800};
constexpr float kItemFactor[5] = {1.0f, 1.4f, 1.9f, 2.9f, 4.2f};

// The key of a reward is rolled like that of a drop, by the step and the difficulty, at most 14 (0x4AD46E..0x4AD5CB).
int reward_key(const rules::LootTables& t, rules::Random& r, int step, int difficulty) {
    const float worth = float(kItemWorth[step]);
    const int bonus = int(worth * kItemFactor[difficulty] * 0.1f);
    return rules::maker_key(rules::roll_quality_key(t.balance(), r, bonus, worth * 0.0025f), 14);
}

}  // namespace

bool Interaction::reward(int flags, int value, int step) {
    static const int kGold[6] = {5, 8, 12, 20, 4, 25};
    static const int kExperience[6] = {10, 8, 12, 8, 4, 15};
    static const int kDifficulty[5] = {1, 2, 10, 20, 30};
    const game::Hero& h = s_.game().hero();
    const int level = s_.character().level();
    const int difficulty = std::clamp(s_.config().hero.difficulty, 0, 4);
    int lowest = 0, highest = 0;
    const auto& values = s_.host().spawn_values();
    const auto sv = values.find((h.cell_y() >> 6) * 100 + (h.cell_x() >> 6));
    if (sv != values.end() && sv->second.set && sv->second.highest > 0) {
        lowest = sv->second.lowest;
        highest = sv->second.highest;
    }
    bool done = false;
    if (flags & 1) {
        sink_->take_gold(int64_t(kGold[step] * value + 100) * (level / 2 + 1));
        done = true;
    }
    if (flags & 2) {
        const int64_t base = int64_t((lowest + highest) / 2 + 2) * (kExperience[step] * value + 100) / 2;
        if (base > 0) {
            s_.combat().add_experience(uint32_t(std::min<int64_t>(base * kDifficulty[difficulty], 0x7FFFFFFF)));
            done = true;
        }
    }
    if (!(flags & 0x7C)) return done;
    // Ein Gegenstand: jede Marke 4, 8, 0x10, 0x20 wählt aus ihren Kategorien und ersetzt die vorige.
    static const std::vector<int> kCategories[4] = {
        {7, 8, 9, 15, 16, 20, 29, 30, 31}, {5, 13}, {6, 13, 17, 18, 19, 21, 22, 23, 24, 25}, {8}};
    rules::Random& rnd = s_.combat().random();
    uint32_t type = 0;
    for (int i = 0; i < 4; ++i) {
        if (!(flags & (4 << i))) continue;
        const int category = kCategories[i][size_t(rnd.below(int(kCategories[i].size())))];
        const uint32_t t =
            rules::choose_item_type(loot(), rnd, category, value + rnd.roll(0, 3), 15, s_.character().hero_class());
        if (t) type = t;
    }
    // 0x40 oder kein Typ: eine Rune (Klassenliste 0x45F410 nicht gelesen, hier die der Beute).
    if ((flags & 0x40) || !type) {
        const std::vector<uint32_t>& runes = rules::rune_types();
        type = runes[size_t(rnd.below(int(runes.size())))];
    }
    // Stufe: zwischen Heldenstufe und 1,05 mal, höchstens die niedrigste Stufe des Sektors (sonst 1).
    const int made = std::min(rnd.roll(level, std::max(level, level * 105 / 100)), std::max(1, lowest));
    const LootItem item = make_loot_item(loot(), rnd, type, made, rules::Difficulty(difficulty),
                                         reward_key(loot(), rnd, step, difficulty));
    // 40 Einheiten vor dem Helden, liegend (0x450680).
    const double l = std::hypot(h.dir_x, h.dir_y);
    double px = h.x + (l > 1e-6 ? h.dir_x / l : 1.0) * kRewardAhead;
    double py = h.y + (l > 1e-6 ? h.dir_y / l : 0.0) * kRewardAhead;
    if (!s_.terrain().walkable(game::unit_to_cell(px), game::unit_to_cell(py), h.floor)) {
        px = h.x;
        py = h.y;
    }
    add_ground_item(item, px, py, h.floor, Vec3{});
    return true;
}

void Interaction::show_count_notices() {
    // Zeile "<Name>:<erreicht> <COUNT_MIDDLE> <verlangt>" (0x94F6D8), am Ende der Text 17631 oder 17643.
    for (const game::CountNotice& n : s_.host().take_count_notices()) {
        InfoLine l;
        if (!n.text.empty()) {
            l.key = n.text;
        } else if (n.done < n.asked) {
            const std::string name =
                n.item ? s_.data().weapon_name(uint32_t(n.type)) : s_.data().creature_name(uint32_t(n.type));
            l.literal =
                name + ":" + std::to_string(n.done) + " " + text("COUNT_MIDDLE") + " " + std::to_string(n.asked);
        } else {
            l.key = n.item ? "res:17643" : "res:17631";
        }
        push_info(std::move(l));
    }
}

}  // namespace sacred::interact
