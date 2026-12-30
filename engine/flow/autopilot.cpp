#include "flow/autopilot.h"

#include "platform/os.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"
#include "flow/autopilot_aim.h"
#include "flow/autopilot_gates.h"
#include "flow/autopilot_gear.h"
#include "flow/autopilot_items.h"
#include "flow/autopilot_march.h"
#include "flow/autopilot_sight.h"
#include "flow/autopilot_text.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/path.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interaction.h"
#include "rules/item_rules.h"

namespace sacred::flow {
namespace {

constexpr int kHz = 60;               // Bilder je Sekunde Ablaufzeit (flow::frame_dt mit festem Schritt)
constexpr int kReadWindow = 60;       // so lange steht ein Fenster, bevor er antwortet (er liest es)
constexpr int kLookAhead = 10;        // so viele Zellen des Wegs voraus klickt er höchstens
constexpr int kBlowSeconds = 60;      // so long he reckons with a blow like the hardest one
constexpr int kSortPause = 90 * kHz;  // frames between two times he sorts the backpack
constexpr int kFoeSight = 8;          // cells: so far he goes for those who fight him
constexpr int kLootReach = 12;        // cells: so far he walks for a potion or loot worth taking
constexpr int kLootRun = 30 * kHz;    // frames on the way to a thing before he clicks it again
constexpr int kOntoReach = 4;         // "gate": from so many cells away he aims at the very cell
constexpr int kRestBelow = 85;        // rests after a fight below this much health (percent) ...
constexpr int kRestUntil = 95;        // ... and goes on from here
constexpr int kRestSeconds = 240;     // at most this long in one go
constexpr int kFriendNear = 30;       // cells: while somebody fights for him there he does not rest
constexpr int kFriendReach = 16;      // cells: so far he leaves the way for him ...
constexpr int kFriendTries = 120;     // ... and for so many tries per foe
constexpr double kFriendFirst = 1e6;  // added to the distance of whoever does not strike a friend
constexpr int kSectorCells = 64;
constexpr int kJump = 100;          // cells off his way: no walk, a portal
constexpr int kPortalReach = 10;    // cells: so near the end of a portal the way back through it lies
constexpr int kVainBlows = 20;      // so many clicks on a foe without effect, then he walks on ...
constexpr int kVainStrikes = 10;    // ... but not before he could strike so often: some blows miss
constexpr int kVainArts = 2;        // so many arts without effect, then he strikes with the weapon
constexpr int kArtRest = 30 * kHz;  // frames before he tries that art again
// A hero who stands wakes enemies up to 800 units away (15 cells), one who runs only up to 400.
constexpr int kWaryLeg = 2 * kHz / 3;  // while wary he clicks on before he has arrived
constexpr int kWokenBy = 16;           // cells: with a sleeping enemy so near he does not rest or tidy up
constexpr int kWalkOn = 3 * kHz;       // frames before he strikes again

struct Verb {
    const char* name;
    int min, max;  // Zahl der Werte, max -1: Rest der Zeile
};
const Verb kVerbs[] = {{"step", 1, -1}, {"limit", 1, 1},    {"await", 1, 2},   {"click", 1, 1},  {"hero", 1, 1},
                       {"key", 1, 1},   {"type", 1, -1},    {"answer", 1, 1},  {"close", 0, 0},  {"talk", 1, 1},
                       {"touch", 1, 1}, {"open", 2, 2},     {"walk", 2, 3},    {"gate", 3, 4},   {"hunt", 3, 4},
                       {"loot", 1, 1},  {"equip", 0, 0},    {"wait", 1, 1},    {"shot", 1, 1},   {"protect", 1, 1},
                       {"wary", 1, 1},  {"remember", 0, 0}, {"compare", 0, 0}, {"expect", 2, 4}, {"gap", 1, -1},
                       {"march", 1, 3}, {"buy", 1, 5},      {"area", 2, 2}};

// The routes are driven in a 1024x768 picture. A larger one (a recording in 1920x1080) keeps that window in the
// middle: far clicks land on roofs and other floors.
RectF click_window(const AutopilotView& v) {
    const float w = float((std::min)(v.width(), 1024)), h = float((std::min)(v.height(), 768));
    return RectF{(float(v.width()) - w) * 0.5f, (float(v.height()) - h) * 0.5f, w, h};
}

// Bildfläche, auf die er in die Welt klickt: nicht über Leiste, Bildnisspalte und Rand.
bool safe_point(const AutopilotView& v, float x, float y) {
    const RectF r = click_window(v);
    return x >= r.x + 0.07f * r.w && x <= r.x + 0.87f * r.w && y >= r.y + 0.10f * r.h && y <= r.y + 0.80f * r.h;
}

// A click left of the window does nothing (app/game_shell.cpp takes mouse_x >= 0 only). After 30 such clicks in a row
// the point moves into the picture: that click walks him towards the foe.
bool into_window(const AutopilotView& v, float& x, float& y, int& outside) {
    const RectF r = click_window(v);
    if (x >= r.x) {
        outside = 0;
        return true;
    }
    if (++outside <= 30) return true;
    x = r.x + 0.07f * r.w;
    y = (std::min)((std::max)(y, r.y + 0.10f * r.h), r.y + 0.80f * r.h);
    return true;
}

// Liegt an der Zelle noch eine Klickfläche eines Skripts (auf irgendeiner Ebene)?
bool area_there(const interact::Interaction& in, int cx, int cy) {
    for (const auto& kv : in.mouse_events())
        if (kv.second.cell.x == cx && kv.second.cell.y == cy) return true;
    return false;
}

uint32_t fnv(const std::string& s) {
    uint32_t h = 2166136261u;
    for (const char c : s) h = (h ^ uint8_t(c)) * 16777619u;
    return h;
}

}  // namespace

std::string RouteStep::text() const {
    std::string t = verb;
    for (const std::string& a : args) t += " " + a;
    return t;
}

RouteSection parse_route(const std::string& name, const std::string& text) {
    RouteSection out;
    out.name = name;
    std::istringstream lines(text);
    std::string line;
    for (int n = 1; std::getline(lines, line); ++n) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        RouteStep s;
        s.line = n;
        if (!(words >> s.verb)) continue;
        for (std::string a; words >> a;) s.args.push_back(a);
        const Verb* verb = nullptr;
        for (const Verb& k : kVerbs)
            if (s.verb == k.name) verb = &k;
        const std::string where = name + " Zeile " + std::to_string(n);
        if (!verb) throw std::runtime_error(where + ": kein Befehl eines Spielers: \"" + s.verb + "\"");
        const int count = int(s.args.size());
        if (count < verb->min || (verb->max >= 0 && count > verb->max))
            throw std::runtime_error(where + ": falsche Zahl der Werte bei \"" + s.verb + "\"");
        out.steps.push_back(std::move(s));
    }
    return out;
}

bool parse_tile(const std::string& text, Tile& out) {
    Tile t;
    char rest = 0;
    if (std::sscanf(text.c_str(), "%d,%d,%d,%d%c", &t.x, &t.y, &t.w, &t.h, &rest) != 4 || t.w < 1 || t.h < 1)
        return false;
    out = t;
    return true;
}

namespace {
std::vector<std::string> route_names(const std::string& dir) {
    std::vector<std::string> names;
    for (const DirEntry& e : list_directory(dir))
        if (!e.is_dir && e.name.size() > 6 && e.name.compare(e.name.size() - 6, 6, ".route") == 0)
            names.push_back(e.name);
    std::sort(names.begin(), names.end());
    return names;
}
}  // namespace

int hero_figure_index(int hero_class) {
    // Reihenfolge der Figuren in der Heldenwahl (ui/hero_figures.cpp figures_gold).
    switch (hero_class) {
        case 2:
            return 0;  // Gladiator
        case 1:
            return 1;  // Seraphim
        case 9:
            return 2;  // Dämonin
        case 8:
            return 3;  // Zwerg
        case 5:
            return 4;  // Waldelfe
        case 3:
            return 5;  // Kampfmagier
        case 4:
            return 6;  // Dunkelelfe
        case 6:
            return 7;  // Vampirin
        default:
            return -1;
    }
}

std::vector<RouteSection> load_routes(const std::string& dir, int hero_class) {
    std::vector<RouteSection> out;
    const auto add = [&out](const std::string& from, const std::string& n) {
        const std::vector<uint8_t> bytes = read_file(path_join(from, n));
        out.push_back(parse_route(n.substr(0, n.size() - 6), std::string(bytes.begin(), bytes.end())));
    };
    if (hero_class == 1) {
        const std::vector<std::string> names = route_names(dir);
        if (names.empty()) throw std::runtime_error("keine Routen in " + dir);
        for (const std::string& n : names) add(dir, n);
        return out;
    }
    // Other classes: the common program start (01_start), their own way from klasse<n> to Treville, then the chapters
    // every class shares, from 09_porto on (the script trees are the same from quest 43).
    if (hero_figure_index(hero_class) < 0)
        throw std::runtime_error("keine Klasse " + std::to_string(hero_class) + " (1 bis 6, 8, 9)");
    const std::string own = path_join(dir, "klasse" + std::to_string(hero_class));
    const std::vector<std::string> names = route_names(own);
    if (names.empty()) throw std::runtime_error("keine Routen für Klasse " + std::to_string(hero_class) + " in " + own);
    add(dir, "01_start.route");
    for (const std::string& n : names) add(own, n);
    for (const std::string& n : route_names(dir))
        if (n >= "09") add(dir, n);
    return out;
}

Autopilot::Autopilot(std::vector<RouteSection> sections, std::string shot_dir,
                     std::function<void(const std::string&)> report)
    : sections_(std::move(sections)), shot_dir_(std::move(shot_dir)), report_(std::move(report)) {
    section_limit_ = 300 * kHz;
}

void Autopilot::say(const std::string& line) {
    log_line("Autopilot: %s", line.c_str());
    if (report_) report_(line);
}

std::string Autopilot::overlay(bool recording) const {
    if (recording) return sections_[section_].name + ", step " + step_;
    if (result_ == AutopilotResult::Done || result_ == AutopilotResult::GapClosed)
        return "fertig, Hilfen: " + std::to_string(helps_);
    if (result_ == AutopilotResult::KnownGap)
        return "fertig, Hilfen: " + std::to_string(helps_) + "\nbis zur bekannten Lücke bei " + step_;
    if (result_ == AutopilotResult::Stuck) return "hängt bei " + step_ + ", Hilfen: " + std::to_string(helps_);
    // Der Abschnitt (Name der Routendatei) dazu: der Schritt S11 allein steht fast den ganzen Lauf da.
    return sections_[section_].name + ", Schritt " + step_ + ", Hilfen " + std::to_string(helps_);
}

void Autopilot::finish(AutopilotResult r) {
    result_ = r;
    const char* what = r == AutopilotResult::Done        ? "durchgelaufen"
                       : r == AutopilotResult::KnownGap  ? "an der bekannten Lücke beendet"
                       : r == AutopilotResult::GapClosed ? "durchgelaufen, obwohl eine Lücke vermerkt ist"
                                                         : "hängt";
    say(format(
        "Ende: %s bei Schritt %s, Hilfen: %d, Tode %d, Heiltränke %d, Kampfkünste %d, Beute geholt %d, verkauft %d, "
        "Heiltränke gekauft %d, Rast %d s, supply runs %d",
        what, step_.c_str(), helps_, deaths_, potions_, arts_used_, scavenged_, sold_, bought_, rested_ / kHz,
        supply_runs_));
}

bool Autopilot::fail(const std::string& why) {
    error_ = why;
    return false;
}

void Autopilot::click_at(float x, float y) {
    Micro m;
    m.x = x;
    m.y = y;
    m.op = Micro::Op::Move;
    queue_.push_back(m);
    m.op = Micro::Op::Press;
    queue_.push_back(m);
    m.op = Micro::Op::Release;
    queue_.push_back(m);
}

void Autopilot::right_click_at(float x, float y) {
    Micro m;
    m.x = x;
    m.y = y;
    m.op = Micro::Op::Move;
    queue_.push_back(m);
    m.op = Micro::Op::PressRight;
    queue_.push_back(m);
    m.op = Micro::Op::ReleaseRight;
    queue_.push_back(m);
}

void Autopilot::key(const std::string& name) {
    Micro m;
    m.op = Micro::Op::Key;
    m.text = name;
    queue_.push_back(m);
}

void Autopilot::click_dialog(AutopilotView& v, int button) {
    queue_.push_back(Micro());  // Look: die Knöpfe liegen erst nach dem Zeichnen fest
    Micro m;
    m.op = Micro::Op::Aim;
    m.aim = [&v, button](float& x, float& y) { return v.dialog_point(button, x, y); };
    queue_.push_back(m);
}

void Autopilot::walk_click(AutopilotView& v, int cx, int cy) {
    const game::GameSession* now = v.session();
    const uint64_t leg = wary_ ? kWaryLeg : 2 * kHz;
    if (now && now->game().hero().gait != game::Gait::Stand && st_.walked && frames_ - st_.walked < leg) return;
    st_.walked = frames_;
    queue_.push_back(Micro());
    Micro m;
    m.op = Micro::Op::Aim;
    m.aim = [this, &v, cx, cy](float& x, float& y) {
        game::GameSession* s = v.session();
        if (!s) return false;
        const game::Hero& h = s->game().hero();
        // Kommt er nicht voran, klickt er näher an sich heran, danach etwas daneben (wie ein Spieler, der um eine
        // Ecke herum will).
        if (std::hypot(h.x - st_.last_x, h.y - st_.last_y) < 8.0)
            ++st_.stuck;
        else
            st_.stuck = 0;
        st_.last_x = h.x;
        st_.last_y = h.y;
        // Pendelt er auf der Stelle (jeder Schritt über 8 Einheiten, nach acht Klicks aber nicht von der Stelle), gilt
        // das auch als festgefahren, und die Versetzung wechselt von Klick zu Klick (#3933).
        if (++st_.far_n >= 8) {
            st_.wander = std::hypot(h.x - st_.far_x, h.y - st_.far_y) < 150.0 ? st_.wander + 1 : 0;
            st_.far_x = h.x;
            st_.far_y = h.y;
            st_.far_n = 0;
        }
        // Every second time "march" has planned again he does without: shifted clicks alone can go round in a circle.
        if (st_.wander && st_.tries % 2 == 0) st_.stuck = (std::max)(st_.stuck, 4 + st_.far_n);
        if (st_.onto && aim_onto(v, game::CellPos{cx, cy, h.floor}, x, y)) return true;
        game::PathOptions opt;  // nur zum Zielen: die Augen des Spielers, gelaufen wird mit der Suche der Sitzung
        opt.window = 255;
        opt.far_limit = 127;
        const game::Path p = game::find_path(s->terrain(), h.cell(), game::CellPos{cx, cy, -1}, opt);
        const game::View& view = v.camera();
        // Shifted clicks can all land on the other floor of a stair: now and then he aims far along his way again.
        const bool anew = st_.stuck >= 6 && st_.stuck % 6 >= 4;
        const int ahead = anew ? kLookAhead : (std::max)(1, kLookAhead - 3 * st_.stuck);
        const auto plain = [&](float px, float py) {
            const AutopilotPick k = v.pick(px, py);
            return safe_point(v, px, py) && !k.creature && !k.object && !k.enemy;
        };
        float foe_x = 0, foe_y = 0;  // where a foe hides his way
        for (int i = (std::min)(int(p.cells.size()), ahead) - 1; i >= 0; --i) {
            const game::CellPos& c = p.cells[size_t(i)];
            double sx = 0, sy = 0;
            game::cell_to_screen(s->terrain(), view, c.x, c.y, (std::max)(0, c.floor), sx, sy);
            if (safe_point(v, float(sx), float(sy)) && v.pick(float(sx), float(sy)).enemy)
                foe_x = float(sx), foe_y = float(sy);
            game::CellPos under;
            if (!plain(float(sx), float(sy)) || !game::screen_to_cell(s->terrain(), view, sx, sy, h.floor, under) ||
                cells(under.x, under.y, c.x, c.y) > 1)
                continue;
            x = float(sx);
            y = float(sy);
            if (st_.stuck >= 4 && !anew) {  // seitlich versetzt, reihum
                const float bx = x + float((st_.stuck % 4 < 2 ? 1 : -1) * 48);
                const float by = y + float((st_.stuck % 2 ? 1 : -1) * 24);
                if (plain(bx, by)) x = bx, y = by;  // not onto the door he has just opened: it would shut again
            }
            return true;
        }
        if (foe_x > 0 && st_.wander % 3 == 1) {  // a sleeping giant covers every step ahead: he strikes him
            x = foe_x;
            y = foe_y;
            return true;
        }
        // Kein Weg im Bild: ein Stück in die Richtung des Ziels.
        const double dx = game::units_to_px_x(game::cell_center_units(cx), game::cell_center_units(cy)) -
                          game::units_to_px_x(h.x, h.y);
        const double dy = game::units_to_px_y(game::cell_center_units(cx), game::cell_center_units(cy)) -
                          game::units_to_px_y(h.x, h.y);
        const double len = (std::max)(1.0, std::hypot(dx, dy));
        const double turn = (st_.stuck % 5 - 2) * 0.6;
        const double ux = (dx * std::cos(turn) - dy * std::sin(turn)) / len;
        const double uy = (dx * std::sin(turn) + dy * std::cos(turn)) / len;
        for (double r = 220; r >= 20; r -= 40) {
            x = float(view.screen_x(game::units_to_px_x(h.x, h.y)) + ux * r);
            y = float(view.screen_y(game::units_to_px_y(h.x, h.y)) + uy * r);
            game::CellPos under;  // beside a doorway there is no ground: the game drops such a click
            if (plain(x, y) && game::screen_to_cell(s->terrain(), view, x, y, h.floor, under)) return true;
        }
        return false;
    };
    queue_.push_back(m);
}

void Autopilot::use_click(AutopilotView& v, uint32_t id, bool creature) {
    queue_.push_back(Micro());
    Micro m;
    m.op = Micro::Op::Aim;
    m.aim = [&v, id, creature](float& x, float& y) {
        const auto hit = [&](float px, float py) {
            const AutopilotPick k = v.pick(px, py);
            const bool inside = px >= 0 && py >= 0 && px < float(v.width()) && py < float(v.height());
            return inside && (creature ? k.creature : k.object) == id && !v.over_bar(px, py);
        };
        if (!creature && v.item_label(id, x, y) && hit(x, y)) return true;
        const scene::ActorHit::Kind kind = creature ? scene::ActorHit::Creature : scene::ActorHit::Object;
        for (const scene::ActorHit& h : v.hits()) {
            if (h.kind != kind || h.id != id) continue;
            const float w = h.x1 - h.x0, t = h.y1 - h.y0;
            const float at[][2] = {{0.5f, 0.5f}, {0.5f, 0.3f}, {0.5f, 0.7f}, {0.3f, 0.5f}, {0.7f, 0.5f}, {0.5f, 0.9f}};
            for (const auto& p : at) {
                x = h.x0 + p[0] * w;
                y = h.y0 + p[1] * t;
                if (hit(x, y)) return true;
            }
        }
        return false;
    };
    queue_.push_back(m);
}

void Autopilot::attack_click(AutopilotView& v, uint32_t enemy, bool right) {
    queue_.push_back(Micro());
    Micro m;
    m.op = Micro::Op::Aim;
    m.right = right;
    m.aim = [this, &v, enemy](float& x, float& y) {
        float any_x = -1, any_y = -1;
        // Erst die Mittelachse, dann die ganze Figur.
        for (const float side : {0.5f, 0.25f, 0.75f, 0.1f, 0.9f}) {
            for (const scene::ActorHit& h : v.hits()) {
                if (h.kind != scene::ActorHit::Creature || h.id != enemy) continue;
                for (const float f : {0.5f, 0.3f, 0.7f, 0.1f, 0.9f}) {
                    x = h.x0 + side * (h.x1 - h.x0);
                    y = h.y0 + f * (h.y1 - h.y0);
                    const AutopilotPick k = v.pick(x, y);
                    // dort ginge der Klick nicht an den Gegner
                    if (!k.enemy || k.creature || k.object || v.over_bar(x, y)) continue;
                    if (k.enemy == enemy) return into_window(v, x, y, outside_);
                    any_x = x, any_y = y;  // ein anderer Gegner steht davor: der tut es auch
                }
            }
            if (any_x >= 0) break;
        }
        x = any_x;
        y = any_y;
        if (any_x < 0) ++aim_misses_;
        return any_x >= 0;
    };
    queue_.push_back(m);
}

std::map<std::string, std::string> Autopilot::fingerprint(AutopilotView& v) const {
    std::map<std::string, std::string> f;
    game::GameSession* s = v.session();
    if (!s || !s->has_character()) return f;
    const game::Hero& h = s->game().hero();
    const game::HeroCharacter& c = s->character();
    f["Zelle"] = format("%d,%d Ebene %d", h.cell_x(), h.cell_y(), h.floor);
    f["Leben"] = format("%d von %d", c.health(), c.max_health());
    f["Stufe"] = format("%d, Erfahrung %u", c.level(), c.experience());
    const game::HeroInventory& inv = c.inventory();
    f["Gold"] = std::to_string(inv.gold());
    std::string items;
    for (const auto& kv : inv.items()) {
        const game::ItemPlace p = inv.place_of(kv.first);
        std::string where = "Zeiger";
        if (p == game::ItemPlace::Backpack) {
            if (const rules::GridItem* g = inv.backpack().find(kv.first)) where = format("%d/%d", g->x, g->y);
        } else if (p == game::ItemPlace::Equipped) {
            for (int slot = 0; slot < rules::kEquipSlots; ++slot)
                if (inv.equipped(slot) == kv.first) where = format("Platz %d", slot);
        }
        items += format("%u@%s ", kv.second.type, where.c_str());
    }
    f["Gegenstände"] = items;
    if (const interact::Interaction* in = v.interaction()) {
        std::string q;
        for (const interact::QuestRecord& r : in->journal().all())
            q += format("%d:%d:%d:%zu ", r.id, r.entered() ? 1 : 0, int(r.state), r.line_keys.size());
        f["Quests"] = q;
        f["liegend"] = std::to_string(in->ground_items().size());
    }
    if (s->has_combat()) f["Tötungen"] = std::to_string(s->combat().stats().kills);
    f["Kreaturen"] = std::to_string(s->population().living_creatures());
    f["Spielzeit"] = format("%.3f", s->time());
    return f;
}

void Autopilot::dump(AutopilotView& v) {
    say(format("Lage: Zustand %s, Bild %dx%d", state_name(v.state()), v.width(), v.height()));
    game::GameSession* s = v.session();
    if (!s || !s->has_character()) return;
    for (const auto& kv : fingerprint(v)) say("  " + kv.first + ": " + kv.second);
    const game::Hero& h = s->game().hero();
    const interact::Interaction* in = v.interaction();
    say(format("  Punkt des Helden: %.2f,%.2f, Stelle auf dem Weg %.2f,%.2f, Ziel %.2f,%.2f E%d, %zu Punkte", h.x, h.y,
               h.walk_x, h.walk_y, h.target_x, h.target_y, h.target_floor, h.way.size()));
    {
        // Die Zellen des Wegs und ob die Sitzung sie betreten lässt (ein Unterschied hielte den Helden fest).
        std::string way;
        for (size_t i = h.next; i < h.way.size(); ++i) {
            const int cx = game::unit_to_cell(h.way[i].x), cy = game::unit_to_cell(h.way[i].y);
            way += format(" %d,%d%s", cx, cy, s->terrain().walkable(cx, cy, h.floor) ? "" : " GESPERRT");
        }
        say("  Weg:" + way);
    }
    if (s->has_combat()) {
        const game::HeroFight& hf = s->combat().hero();
        say(
            format("  Kampf: Phase %d, Ziel %u, Gang %d, Angreifer %u; Inventar %s (selbst geöffnet: %s), Kunst läuft: "
                   "%s (%u), "
                   "Klicks auf einen Gegner ohne Treffer: %d",
                   int(hf.phase), hf.target, int(h.gait), attacker(*s, 3), v.inventory_open() ? "offen" : "zu",
                   tidy_open_ ? "ja" : "nein", s->combat().arts().busy() ? "ja" : "nein",
                   unsigned(s->combat().arts().current()), aim_misses_));
        for (const std::string& c : clicks_) say("  letzter Klick: " + c);
        say(format(
            "  Schlag: seit %.2f s von %.2f s, Tempo %.2f, Waffenart %d, Treffer %d, Schläge übrig %d, gehalten %d",
            hf.phase_time, hf.strike_len, hf.strike_rate, hf.weapon_class, hf.hits_done, hf.strikes_left,
            int(hf.held)));
    }
    if (in) {
        std::string fired;
        const auto& names = in->fired();
        for (size_t i = names.size() > 8 ? names.size() - 8 : 0; i < names.size(); ++i) fired += names[i] + " ";
        const interact::TriggerBox* box = in->triggers().box_at(h.cell_x(), h.cell_y(), h.floor);
        say("  Auslöseflächen: zuletzt " + (fired.empty() ? std::string("keine") : fired) + ", unter dem Helden " +
            (box ? box->name : std::string("keine")));
    }
    if (in && in->window_open()) {
        const interact::DialogWindow& w = in->window();
        say(format("  Fenster: Dialog %s, Sprecher %u, %zu Knöpfe", w.dialog.c_str(), w.speaker, w.buttons.size()));
        for (const std::string& k : w.text_keys) say("    " + in->display_text(k).substr(0, 120));
    }
    if (in) {
        for (const interact::QuestRecord* q : in->journal().accepted()) {
            const std::string goal = q->goal.cell ? format("Zelle %d,%d", q->goal.x, q->goal.y) : q->goal.object;
            say(format("  Quest %d (%s): %s, Ziel %s", q->id, in->display_text(q->title_key).c_str(),
                       q->state == interact::QuestState::Open ? "offen" : "beendet", goal.c_str()));
        }
        for (const interact::GroundItem& g : in->ground_items())
            if (const game::WorldObject* o = object_by_id(*s, g.object))
                say(format("  liegt %u: %s bei %d,%d", g.object, in->item_name(g.item).c_str(), o->cx, o->cy));
    }
    say("  Figuren bis 20 Zellen:");
    for (const game::Creature& c : s->population().creatures()) {
        if (c.gone || cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) > 20) continue;
        const game::CreatureFight* f = s->has_combat() ? s->combat().fight(c.id) : nullptr;
        bool drawn = false;
        for (const scene::ActorHit& a : v.hits())
            drawn = drawn || (a.kind == scene::ActorHit::Creature && a.id == c.id);
        say(format("    %u Typ %d %s %d,%d E%d%s%s Kampf %d Leben %d", c.id, c.type,
                   in ? in->creature_name(c).c_str() : "", c.cell_x(), c.cell_y(), c.floor,
                   c.hostile ? " feindlich" : "", drawn ? " im Bild" : "", f ? int(f->phase) : -1, f ? f->health : -1));
    }
    say("  Besitz:");
    const game::HeroInventory& inv = s->character().inventory();
    for (const auto& kv : inv.items())
        say(format("    %s (Typ %u, %s)", s->data().weapon_name(kv.second.type).c_str(), kv.second.type,
                   inv.place_of(kv.first) == game::ItemPlace::Equipped ? "angelegt" : "Rucksack"));
}

Autopilot::Step Autopilot::step_await(AutopilotView& v, const RouteStep& s) {
    const State now = v.state();
    // A film can start and end within the step before (touch, SAC-5930): it counts.
    if (state_name(now) == s.args[0] || (s.args[0] == state_name(State::Movie) && films_before_ > 0)) {
        cooldown_ = 0;
        return Step::Done;
    }
    if (s.args.size() > 1 && (now == State::Logos || now == State::Movie) && ++st_.quiet % 30 == 0) key("esc");
    return Step::Busy;
}

Autopilot::Step Autopilot::step_click(AutopilotView& v, const RouteStep& s) {
    const std::string target =
        s.verb == "hero" ? "hero:" + (s.args[0] == "class" ? std::to_string(hero_figure_index(hero_class_)) : s.args[0])
                         : s.args[0];
    float x = 0, y = 0;
    if (++st_.quiet < 20 || !v.target(target, x, y)) return Step::Busy;
    click_at(x, y);
    cooldown_ = 30;
    return Step::Done;
}

Autopilot::Step Autopilot::step_answer(AutopilotView& v, int button) {
    const interact::Interaction* in = v.interaction();
    const bool open = in && in->window_open();
    if (st_.phase == 0) {
        if (!open || ++st_.quiet < kReadWindow) return Step::Busy;
        st_.serial = in->window().serial;
        click_dialog(v, button);
        st_.phase = 1;
        cooldown_ = 30;
        return Step::Busy;
    }
    if (!open || in->window().serial != st_.serial) return Step::Done;
    if (++st_.tries > 3) {
        fail("der Knopf des Fensters reagiert nicht");
        return Step::Failed;
    }
    st_.phase = 0;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_close(AutopilotView& v) {
    const interact::Interaction* in = v.interaction();
    if (!in || !in->window_open()) return ++st_.quiet > 90 ? Step::Done : Step::Busy;
    st_.quiet = 0;
    if (++st_.tries > 40) {
        fail("die Fenster hören nicht auf");
        return Step::Failed;
    }
    cooldown_ = kReadWindow;
    click_dialog(v, 0);
    return Step::Busy;
}

Autopilot::Step Autopilot::step_walk(AutopilotView& v, int cx, int cy, int radius) {
    game::GameSession* s = v.session();
    if (!s || v.state() != State::Playing) return Step::Busy;
    const game::Hero& h = s->game().hero();
    if (cells(h.cell_x(), h.cell_y(), cx, cy) <= radius) return Step::Done;
    walk_click(v, cx, cy);
    cooldown_ = 10;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_gate(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!session || v.state() != State::Playing) return Step::Busy;
    const game::Hero& h = session->game().hero();
    // "gate <Name> <zx> <zy>": das Tor ist ein benanntes Objekt (ein Teleporter, den ein Skript aufstellt).
    const bool named = s.args.size() == 3;
    const size_t to = named ? 1 : 2;
    if (!named) gate_x_ = number(s, 0), gate_y_ = number(s, 1);
    if (cells(h.cell_x(), h.cell_y(), number(s, to), number(s, to + 1)) <= 5) return Step::Done;
    // Ein Sprung des Helden um mehr als 30 Zellen von einem Bild zum nächsten ist der Teleport durch das Tor, auch wenn
    // er nicht bei der angegebenen Zielstelle landet (Zielstelle 0 0, wenn sie nicht bekannt ist).
    constexpr int kOnWay = 1, kBack = 2;
    const bool jumped = st_.phase > 0 && cells(h.cell_x(), h.cell_y(), st_.jump_x, st_.jump_y) > 30;
    const bool elsewhere = !named && cells(st_.jump_x, st_.jump_y, gate_x_, gate_y_) > kPortalReach;
    st_.jump_x = h.cell_x(), st_.jump_y = h.cell_y();
    if (jumped) {
        say(format("gate: Teleport nach %d,%d", h.cell_x(), h.cell_y()));
        // Far from this gate he stepped on another one (the one he has just come out of): back through it.
        const interact::Interaction* in = v.interaction();
        game::CellPos portal;
        const bool back = st_.phase == kOnWay && elsewhere && in &&
                          MarchDoors(*session, *in).portal_near(h.cell(), kPortalReach, portal);
        if (!back && st_.phase != kBack) return Step::Done;
        st_.phase = back ? kBack : kOnWay;
        st_.goal_x = portal.x, st_.goal_y = portal.y;
    }
    st_.phase = (std::max)(st_.phase, kOnWay);
    int gx = 0, gy = 0;
    if (st_.phase == kBack) {
        gx = st_.goal_x, gy = st_.goal_y;
    } else if (!named) {
        gx = number(s, 0), gy = number(s, 1);
    } else if (const game::WorldObject* o = session->population().find_object(s.args[0])) {
        gx = o->cx, gy = o->cy;
    } else {
        fail("kein Objekt mit dem Namen " + s.args[0]);
        return Step::Failed;
    }
    st_.onto = true;
    walk_click(v, gx, gy);
    cooldown_ = 10;
    return Step::Busy;
}

bool Autopilot::aim_onto(AutopilotView& v, const game::CellPos& gate, float& x, float& y) {
    game::GameSession& s = *v.session();
    const game::Hero& h = s.game().hero();
    if (cells(h.cell_x(), h.cell_y(), gate.x, gate.y) > kOntoReach) return false;
    // In turn: the cell itself, twice, a cell behind it, and the usual click of walk_click.
    const int turn = st_.onto_tries++;
    const bool on_it = h.cell_x() == gate.x && h.cell_y() == gate.y;
    if (turn % 4 == 3 && !on_it) return false;
    const GroundPick ground = [&](float px, float py, game::CellPos& under) {
        const AutopilotPick k = v.pick(px, py);
        return safe_point(v, px, py) && !k.creature && !k.object && !k.enemy &&
               game::screen_to_cell(s.terrain(), v.camera(), px, py, h.floor, under);
    };
    const auto aim = [&](const game::CellPos& c) {
        double sx = 0, sy = 0;
        game::cell_to_screen(s.terrain(), v.camera(), c.x, c.y, h.floor, sx, sy);
        float px = float(sx), py = float(sy);
        if (!aim_at_cell(ground, c, px, py)) return false;
        x = px, y = py;
        return true;
    };
    if (!on_it && turn % 4 < 2 && aim(gate)) return true;
    const std::vector<game::CellPos> behind = cells_behind(s.terrain(), h.cell(), gate);
    for (size_t i = 0; i < behind.size(); ++i)
        if (aim(behind[(size_t(turn) * 5 + i) % behind.size()])) return true;
    return false;
}

bool Autopilot::march_goal(AutopilotView& v, const RouteStep& s, MarchGoal& g) {
    game::GameSession* session = v.session();
    if (std::isdigit(uint8_t(s.args[0][0]))) {
        if (s.args.size() < 2) return fail("march braucht zwei Zellkoordinaten oder einen Namen");
        g.x = number(s, 0), g.y = number(s, 1);
        if (s.args.size() > 2) g.radius = number(s, 2);
        if (s.args.size() > 3) g.floor = number(s, 3);  // only the way to a merchant
        return true;
    }
    g.radius = s.args.size() > 1 ? number(s, 1) : 4;
    const bool same_floor = s.args.size() > 2 && s.args[2] == "floor";  // "march <Name> <r> floor": auch das Stockwerk
    if (const game::Creature* c = session->population().find_creature(s.args[0])) {
        g.x = c->cell_x(), g.y = c->cell_y(), g.floor = same_floor ? c->floor : -1;
    } else if (const game::WorldObject* o = session->population().find_object(s.args[0])) {
        g.x = o->cx, g.y = o->cy, g.floor = same_floor ? o->floor : -1;
    } else if (!st_.way.empty()) {  // das Ziel ist unterwegs gefallen oder gegangen: zur Stelle, wo es stand
        g.x = st_.goal_x, g.y = st_.goal_y, g.floor = st_.goal_floor;
    } else {
        return fail("nichts mit dem Namen " + s.args[0]);
    }
    return true;
}

Autopilot::Step Autopilot::step_march(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!session || v.state() != State::Playing) return Step::Busy;
    const game::Hero& h = session->game().hero();
    MarchGoal goal;
    if (!march_goal(v, s, goal)) return Step::Failed;
    const int gx = goal.x, gy = goal.y, radius = goal.radius;
    if (cells(h.cell_x(), h.cell_y(), gx, gy) <= radius && (goal.floor < 0 || goal.floor == h.floor)) return Step::Done;

    const interact::Interaction* in = v.interaction();
    if (!in) return Step::Busy;
    const MarchDoors doors(*session, *in);
    // Wie weit er auf dem Weg ist: die nächste Zelle ab der bisherigen Stelle.
    size_t at = st_.along;
    int off = 1 << 30;
    for (size_t i = st_.along; i < st_.way.size() && i < st_.along + 60; ++i) {
        const int d = cells(h.cell_x(), h.cell_y(), st_.way[i].x, st_.way[i].y);
        if (d <= off && st_.way[i].floor == h.floor) off = d, at = i;
    }
    const bool fighting = session->has_combat() && session->combat().hero().phase != game::HeroFight::Phase::Idle;
    if (at > st_.along)
        st_.along = at, st_.quiet = 0;
    else if (!fighting)
        ++st_.quiet;

    const bool lost = off > 24, moved = cells(gx, gy, st_.goal_x, st_.goal_y) > 8, stalled = st_.quiet > 40;
    // The sectors around him fill as he goes: in each new one he looks again where enemies stand.
    // Once each: with two ways of about the same length he would turn round at the border for ever.
    const int sector = h.cell_y() / kSectorCells * kSectorCells + h.cell_x() / kSectorCells;
    const bool look_again = wary_ && !st_.sectors.count(sector) && !attacker(*session, 8);
    const bool jumped = !st_.way.empty() && off > kJump;
    if (st_.way.empty() || lost || moved || stalled || look_again) {
        st_.sectors.insert(sector);
        if (stalled) {
            // Ab dem zweiten Mal an derselben Stelle die Zellen vor ihm meiden.
            if (++st_.tries > 1)
                for (size_t i = st_.along + 1; i < st_.way.size() && i < st_.along + 6; ++i)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            st_.avoid.insert((st_.way[i].y + dy) * game::kWorldCells + st_.way[i].x + dx);
            say(format("march: hängt bei %d,%d, plant neu (%d)", h.cell_x(), h.cell_y(), st_.tries));
        }
        if (st_.tries > 12) {
            fail(format("march kommt bei %d,%d nicht weiter", h.cell_x(), h.cell_y()));
            return Step::Failed;
        }
        const MarchPlan plan =
            plan_march(session->vfs(), &doors, h.cell(), gx, gy, (std::max)(0, radius - 1), st_.avoid, goal.floor,
                       wary_ ? enemies(*session) : std::vector<game::CellPos>(), wary_);
        say(format("march %d,%d: %zu Zellen ab %d,%d%s", gx, gy, plan.cells.size(), h.cell_x(), h.cell_y(),
                   plan.reached ? "" : format(", nur bis %d,%d", plan.end.x, plan.end.y).c_str()));
        // A step beside the way took him through a portal: the way back is the one next to him.
        game::CellPos portal;
        if (!plan.reached && jumped && doors.portal_near(h.cell(), kPortalReach, portal))
            gate_x_ = portal.x, gate_y_ = portal.y;
        // A fight beside the far end of a gate can put him on it again: outside, with no way on, he takes it again.
        if (!plan.reached && cells(h.cell_x(), h.cell_y(), gate_x_, gate_y_) <= kPortalReach) {
            say(format("march: zurück durch das Tor bei %d,%d", gate_x_, gate_y_));
            ++st_.tries, st_.way.clear(), st_.onto = true;
            walk_click(v, gate_x_, gate_y_);
            cooldown_ = 30;
            return Step::Busy;
        }
        if (plan.cells.empty() || (!plan.reached && cells(h.cell_x(), h.cell_y(), plan.end.x, plan.end.y) <= 4)) {
            for (const std::string& row : march_map(*session, gx, gy)) say(row);
            if (cells(h.cell_x(), h.cell_y(), gx, gy) > 20) {  // auch die Umgebung des Helden: er sitzt vielleicht fest
                say(format("Umgebung des Helden bei %d,%d:", h.cell_x(), h.cell_y()));
                for (const std::string& row : march_map(*session, h.cell_x(), h.cell_y())) say(row);
            }
            fail(format("kein Weg nach %d,%d, nur bis %d,%d", gx, gy, plan.end.x, plan.end.y));
            return Step::Failed;
        }
        st_.way = plan.cells;
        st_.along = 0;
        st_.quiet = 0;
        st_.goal_x = gx, st_.goal_y = gy, st_.goal_floor = goal.floor;
    }
    // Eine geschlossene Tür auf dem Weg vor ihm öffnet er mit einem Klick.
    size_t ahead = (std::min)(st_.along + 12, st_.way.size() - 1);
    for (size_t i = st_.along; i <= ahead; ++i) {
        const uint32_t door = doors.closed_door(st_.way[i].x, st_.way[i].y);
        if (!door) continue;
        if (i >= st_.along + 8 || cells(h.cell_x(), h.cell_y(), st_.way[i].x, st_.way[i].y) > 7) {
            // A click behind the shut door would send him round the house, and from there back again for ever.
            if (i > st_.along) ahead = i - 1;
            break;
        }
        // Every second try he comes closer first: the door can lie outside the picture.
        const bool closer = st_.attempts[door]++ % 2 == 1 && i > st_.along;
        say(format("march: Tür bei %d,%d %s", st_.way[i].x, st_.way[i].y, closer ? "näher heran" : "öffnen"));
        if (closer)
            walk_click(v, st_.way[i - 1].x, st_.way[i - 1].y);
        else
            use_click(v, door);
        cooldown_ = closer ? 60 : 120;
        return Step::Busy;
    }
    const game::CellPos& next = st_.way[ahead];
    walk_click(v, next.x, next.y);
    cooldown_ = 10;
    return Step::Busy;
}

Autopilot::Step Autopilot::touch_object(AutopilotView& v, const game::WorldObject& o) {
    const game::Hero& h = v.session()->game().hero();
    const int away = cells(h.cell_x(), h.cell_y(), o.cx, o.cy);
    // Used when the walk after the click ended beside it. A blow at a foe in between drops the order: click again,
    // at most eight times (a thing he uses from farther off).
    if (st_.tries > 0 && h.gait == game::Gait::Stand && (away <= 2 || st_.tries >= 8)) return Step::Done;
    if (away > 6) {
        walk_click(v, o.cx, o.cy);
        cooldown_ = 30;
        return Step::Busy;
    }
    ++st_.tries;
    use_click(v, o.id);
    cooldown_ = 120;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_talk(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing) return Step::Busy;
    const game::Creature* c = session->population().find_creature(s.args[0]);
    if (!c && s.verb == "touch") {  // a named thing with a function (the pump switch of the dam, res:SCHALTER_STAUDAMM)
        if (const game::WorldObject* o = session->population().find_object(s.args[0])) return touch_object(v, *o);
    }
    if (!c) {
        // Was er angeklickt hat und danach weg ist, hat sich durch sein eigenes Gespräch entfernt (das Dämonenhorn
        // 18238: Cinematic2 beginnt Quest 56 und nimmt die Kreatur fort): der Klick zählt.
        if (st_.tries > 0) return Step::Done;
        fail("keine Kreatur mit dem Namen " + s.args[0]);
        return Step::Failed;
    }
    if (in->window_open()) {
        if (in->window().speaker == c->id) return Step::Done;
        cooldown_ = kReadWindow;
        click_dialog(v, 0);
        return Step::Busy;
    }
    // Ein Klick während einer Kampfkunst ginge verloren (module-combat.md "Kampfkünste im Spiel").
    if (session->has_combat() && session->combat().arts().playing()) return Step::Busy;
    if (!walk_up_to(v, *c)) return Step::Busy;
    if (s.verb == "touch" && st_.tries > 0) return Step::Done;  // einmal angeklickt, ein Fenster muss nicht kommen
    if (++st_.tries > 15) {
        fail("die Kreatur antwortet nicht auf Klicks");
        return Step::Failed;
    }
    click_creature(v, c->id);
    return Step::Busy;
}

bool Autopilot::walk_up_to(AutopilotView& v, const game::Creature& c) {
    const game::Hero& h = v.session()->game().hero();
    if (c.floor == h.floor && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= 4) return true;
    walk_click(v, c.cell_x(), c.cell_y());
    cooldown_ = 10;
    return false;
}

void Autopilot::click_creature(AutopilotView& v, uint32_t id) {
    use_click(v, id, true);
    cooldown_ = 90;
}

Autopilot::Step Autopilot::step_open(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing) return Step::Busy;
    const int cx = number(s, 0), cy = number(s, 1);
    const game::WorldObject* box = nullptr;
    for (const game::WorldObject& o : session->population().objects())
        if (!o.gone && o.cx == cx && o.cy == cy && session->types().get(o.type).category == 4) box = &o;
    if (!box) {
        fail("kein Behälter in der Zelle");
        return Step::Failed;
    }
    if (in->container_emptied(*box)) {
        cooldown_ = 60;
        return Step::Done;
    }
    const game::Hero& h = session->game().hero();
    if (cells(h.cell_x(), h.cell_y(), cx, cy) > 6) {
        walk_click(v, cx, cy);
        cooldown_ = 30;
        return Step::Busy;
    }
    if (++st_.tries > 15) {
        fail("der Behälter lässt sich nicht öffnen");
        return Step::Failed;
    }
    use_click(v, box->id);
    cooldown_ = 120;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_area(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing) return Step::Busy;
    const int cx = number(s, 0), cy = number(s, 1);
    // A blow at a foe drops the walk to the area: click again while it is still there, at most eight times. What
    // the area does is checked by an `expect`.
    if (st_.tries > 0) {
        if (session->game().hero().gait != game::Gait::Stand) return Step::Busy;
        if (!area_there(*in, cx, cy) || st_.tries >= 8) return Step::Done;
    }
    // A foe under the point takes the click as a blow at him: down with him first, such a click is no try.
    double px = 0, py = 0;
    game::cell_to_screen(session->terrain(), v.camera(), cx, cy, session->game().hero().floor, px, py);
    const uint32_t foe = v.pick(float(px), float(py)).enemy;
    if (foe && ++st_.quiet <= 40) {
        attack_click(v, foe);
        cooldown_ = 20;
        return Step::Busy;
    }
    if (session->has_combat() && session->combat().arts().playing()) return Step::Busy;
    // Among foes the next blow drops the walk again: those clicks do not use up his tries.
    const bool fighting = session->has_combat() && attacker(*session, 8);
    st_.tries = fighting && ++st_.quiet <= 200 ? 1 : st_.tries + 1;
    queue_.push_back(Micro());
    Micro m;
    m.op = Micro::Op::Aim;
    m.aim = [&v, cx, cy](float& x, float& y) {
        game::GameSession* now = v.session();
        if (!now) return false;
        double sx = 0, sy = 0;
        const int floor = now->game().hero().floor;
        game::cell_to_screen(now->terrain(), v.camera(), cx, cy, floor, sx, sy);
        x = float(sx), y = float(sy);
        return safe_point(v, x, y);
    };
    queue_.push_back(m);
    cooldown_ = 60;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_hunt(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!session || !session->has_combat() || v.state() != State::Playing) return Step::Busy;
    const int cx = number(s, 0), cy = number(s, 1), radius = number(s, 2);
    // A fourth value names one he has to kill wherever it is (the leader whose death opens the door).
    // With "!" before the name he leaves that one alone (its death would end the scene too early).
    const std::string who = s.args.size() > 3 ? s.args[3] : "";
    const bool spare = !who.empty() && who[0] == '!';
    const game::Creature* named =
        who.empty() ? nullptr : session->population().find_creature(spare ? who.substr(1) : who);
    const uint32_t spared = spare && named ? named->id : 0;
    if (spare) named = nullptr;
    const game::Hero& h = session->game().hero();
    uint32_t target = 0;
    double best = 1e18;
    for (const game::Creature& c : session->population().creatures()) {
        if (c.gone || c.id == spared || st_.refused.count(c.id) || !session->combat().attackable(c.id)) continue;
        const bool here = cells(c.cell_x(), c.cell_y(), cx, cy) <= radius;
        const bool on_me = engaged(*session, c.id) && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= 6;
        // With a named one, whoever he went for that walks off is finished too.
        const bool gone_off =
            !who.empty() && !spare && st_.attempts.count(c.id) && cells(c.cell_x(), c.cell_y(), cx, cy) <= radius + 20;
        const bool sought = st_.phase && named && c.id == named->id;
        if (!here && !on_me && !gone_off && !sought) continue;
        double d = std::hypot(c.x - h.x, c.y - h.y);
        // In a crowd another one is nearest every moment: he finishes the one he has begun with.
        if (c.id == foe_ && frames_ >= foe_leave_until_ && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= 3)
            d = 0;
        // Whoever strikes a friend comes first: the abbess dies beside him while he brings down his own foes.
        if (!fights_friend(*session, c.id)) d += kFriendFirst;
        if (d < best) best = d, target = c.id;
    }
    if (target) {
        st_.quiet = 0;
        const game::Creature* c = creature_by_id(*session, target);
        const game::HeroFight& hf = session->combat().hero();
        const bool close_by = cells(c->cell_x(), c->cell_y(), h.cell_x(), h.cell_y()) <= 6;
        if (session->combat().arts().playing() && close_by) {  // eine Kunst wird gespielt: nichts dazwischen klicken
                                                               // (geht er noch hin, gibt ein Klick sie auf)
            cooldown_ = 10;
            return Step::Busy;
        }
        if (close_by && frames_ < foe_leave_until_) {  // his blows did not land: goes around him, a side at a time
            static const int sides[4][2] = {{3, 0}, {0, 3}, {-3, 0}, {0, -3}};
            const int* side = sides[foe_side_ % 4];
            walk_click(v, c->cell_x() + side[0], c->cell_y() + side[1]);
            cooldown_ = 30;
            return Step::Busy;
        }
        if (close_by && blows_in_vain(*session, target)) return Step::Busy;
        if (close_by && !session->combat().hero_dead() && use_art(v, target)) return Step::Busy;
        if (hf.target == target && hf.phase != game::HeroFight::Phase::Idle) {
            // An approach that ends before a closed door never arrives: after a minute without a step he lets that one
            // be.
            const bool held = hf.phase == game::HeroFight::Phase::Approach && h.x == st_.held_x && h.y == st_.held_y;
            st_.held = held ? st_.held + 1 : 0;
            st_.held_x = h.x, st_.held_y = h.y;
            if (st_.held > 240) {
                st_.refused.insert(target);
                say(format("Kreatur %u (Typ %d): er kommt nicht näher", target, c->type));
            }
            cooldown_ = 15;
            return Step::Busy;
        }
        if (cells(c->cell_x(), c->cell_y(), h.cell_x(), h.cell_y()) > 7) {
            // Kommt er in einer Minute nicht hin (hinter Mauern, auf einem anderen Stockwerk), lässt er sie.
            if (++st_.attempts[target] > 120) {
                st_.refused.insert(target);
                say(format("Kreatur %u (Typ %d) bei %d,%d ist nicht zu erreichen", target, c->type, c->cell_x(),
                           c->cell_y()));
            }
            walk_click(v, c->cell_x(), c->cell_y());
            cooldown_ = 30;
            return Step::Busy;
        }
        if (++st_.attempts[target] > 300) {
            st_.refused.insert(target);
            say(format("Kreatur %u (Typ %d) ließ sich nicht besiegen", target, c->type));
        }
        attack_click(v, target);
        cooldown_ = 20;
        return Step::Busy;
    }
    if (cells(h.cell_x(), h.cell_y(), cx, cy) > 4) {
        // A blow beside a portal can put him on it: the way back is the one next to him.
        game::CellPos to{cx, cy, h.floor};
        const interact::Interaction* in = v.interaction();
        st_.onto = in && cells(h.cell_x(), h.cell_y(), cx, cy) > 100 &&
                   MarchDoors(*session, *in).portal_near(h.cell(), kPortalReach, to);
        walk_click(v, to.x, to.y);
        cooldown_ = 30;
        return Step::Busy;
    }
    if (session->combat().arts().playing()) return Step::Busy;  // die letzte Kunst erst ausspielen
    if (++st_.quiet <= 90) return Step::Busy;
    // The hunt does not end while the named one lives: from here on he is sought wherever he is (st_.phase).
    if (!named || st_.phase || !session->combat().attackable(named->id)) return Step::Done;
    st_.phase = 1;
    return Step::Busy;
}

// Whether he is still on his way to a thing. The search repeated on the way (0x4F5EF3) can send him to and fro between
// two cells for ever: after kLootRun frames the answer is no, and he clicks anew.
static bool under_way(const game::Hero& h, uint64_t frame, uint64_t& since) {
    if (h.gait != game::Gait::Stand) {
        if (!since) since = frame;
        if (frame - since < uint64_t(kLootRun)) return true;
    }
    since = 0;
    return false;
}

Autopilot::Step Autopilot::step_loot(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing) return Step::Busy;
    const game::Hero& h = session->game().hero();
    uint32_t target = 0;
    int best = number(s, 0) + 1, reach = 2 * number(s, 0) + 1;
    uint32_t key = 0;
    for (const interact::GroundItem& g : in->ground_items()) {
        const game::WorldObject* o = object_by_id(*session, g.object);
        if (!o || st_.refused.count(g.object)) continue;
        const int d = cells(o->cx, o->cy, h.cell_x(), h.cell_y());
        if (d < best) best = d, target = g.object;
        if (!g.take.empty() && d < reach) reach = d, key = g.object;
    }
    // What runs a script on pickup (a key, a rune) is not left behind because the rest drew him away from it.
    if (!target && key) target = key, best = reach;
    // Was er angeklickt hat und nicht mehr liegt, ist aufgehoben.
    if (st_.target && !in->ground_item(st_.target)) ++st_.phase, st_.target = 0;
    if (!target) {
        if (++st_.quiet <= 60) return Step::Busy;
        say(format("aufgehoben: %d", st_.phase));
        return Step::Done;
    }
    st_.quiet = 0;
    if (under_way(h, frames_, st_.since)) return Step::Busy;
    // A thing whose pickup runs a script (a key, a rune) opens the way. Far off it lies outside the picture or under
    // the bar, where no click lands: after four tries he walks up to it first.
    const interact::GroundItem* wanted = in->ground_item(target);
    const bool opens = wanted && !wanted->take.empty();
    if (++st_.attempts[target] > (opens ? 24 : 4)) {
        st_.refused.insert(target);
        say(format("Gegenstand %u ließ sich nicht aufheben, %d Zellen im Rucksack frei", target,
                   session->character().inventory().backpack().free_cells()));
        return Step::Busy;
    }
    st_.target = target;
    if (st_.attempts[target] > 4 && best > 3) {
        const game::WorldObject* o = object_by_id(*session, target);
        walk_click(v, o->cx, o->cy);
    } else {
        use_click(v, target);
    }
    cooldown_ = 60;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_equip(AutopilotView& v) {
    game::GameSession* session = v.session();
    if (!session || !session->has_character() || v.state() != State::Playing) return Step::Busy;
    const game::HeroCharacter& hero = session->character();
    const game::HeroInventory& inv = hero.inventory();
    if (++st_.tries > 40) {
        fail(format("Anlegen kommt nicht voran (Teil %d)", st_.phase));
        return Step::Failed;
    }
    cooldown_ = 30;
    float x = 0, y = 0;
    switch (st_.phase) {
        case 0:
            if (!v.inventory_open())
                key("i");
            else
                st_.phase = 1;
            return Step::Busy;
        case 1: {
            uint32_t pick = 0;
            bool pick_free = false;
            const rules::RequirementInput who = hero.requirements();
            for (const auto& kv : inv.items()) {
                const game::InventoryItem& it = kv.second;
                if (inv.place_of(kv.first) != game::ItemPlace::Backpack || it.category == rules::cat::Potion ||
                    it.category == rules::cat::Rune || it.category == rules::cat::Book)
                    continue;
                const int slot = inv.slot_for(it);
                if (slot < 0 || game::HeroInventory::may_use(it, who) != game::InventoryResult::Ok) continue;
                // Zuletzt Gefundenes zuerst (größte Kennung), ein freier Platz geht vor einem Tausch.
                const bool free = !inv.equipped(slot);
                if (free || !pick_free) pick = kv.first, pick_free = free;
            }
            if (!pick) {
                fail("kein anlegbarer Gegenstand im Rucksack");
                return Step::Failed;
            }
            const rules::GridItem* g = inv.backpack().find(pick);
            if (!g || !v.target(format("hud:cell:%d:%d", g->x, g->y), x, y)) return Step::Busy;
            st_.item = pick;
            st_.phase = 2;
            click_at(x, y);
            return Step::Busy;
        }
        case 2: {
            const game::InventoryItem* held = inv.held_item();
            if (!held || held->id != st_.item) {
                st_.phase = 1;
                return Step::Busy;
            }
            const int slot = inv.slot_for(*held);
            const bool hand = slot == rules::kRightHand || slot == rules::kLeftHand;
            if (!v.target(hand ? std::string("hud:weapon") : format("hud:slot:%d", slot), x, y)) return Step::Busy;
            st_.phase = 3;
            click_at(x, y);
            return Step::Busy;
        }
        case 3:
            if (inv.place_of(st_.item) != game::ItemPlace::Equipped) {
                fail("der Gegenstand ließ sich nicht anlegen");
                return Step::Failed;
            }
            say(format("angelegt: Typ %u", inv.item(st_.item)->type));
            st_.phase = 4;
            return Step::Busy;
        default:
            return Step::Done;  // die Route macht das Bild und schließt mit "key i"
    }
}

namespace {

enum class Expected { Met, Unmet, Unknown };

Expected met(bool yes) {
    return yes ? Expected::Met : Expected::Unmet;
}

Expected expectation(game::GameSession& session, const interact::Interaction& in, const RouteStep& s) {
    const std::string& what = s.args[0];
    const size_t n = s.args.size();
    if (what == "quest" && n == 3) {
        const interact::QuestRecord* q = in.journal().find(number(s, 1));
        const bool open = s.args[2] == "open";
        return met(q && q->entered() && (q->state == interact::QuestState::Open) == open);
    }
    if (what == "kills" && n == 2)
        return met(session.has_combat() && session.combat().stats().kills >= uint64_t(number(s, 1)));
    // expect area <cx> <cy> gone: die Klickfläche ist ausgelöst (66)
    if (what == "area" && n == 4) return met(!area_there(in, number(s, 1), number(s, 2)));
    if (what == "dialog" && n == 3) {  // expect dialog <name> <function>: she offers it
        const game::Creature* c = session.population().find_creature(s.args[1]);
        return met(c && c->dialog && c->dialog_name == s.args[2]);
    }
    if (what == "clear" && n == 4) return met(clear_of_enemies(session, number(s, 1), number(s, 2), number(s, 3)));
    return Expected::Unknown;
}

}  // namespace

Autopilot::Step Autopilot::step_expect(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing) return Step::Busy;  // still loading (-autopilot-from)
    const Expected result = expectation(*session, *in, s);
    if (result == Expected::Met) return Step::Done;
    fail(result == Expected::Unknown ? std::string("unbekannte Erwartung") : "Erwartung nicht erfüllt: " + s.text());
    return Step::Failed;
}

Autopilot::Step Autopilot::step_compare(AutopilotView& v) {
    const std::map<std::string, std::string> now = fingerprint(v);
    std::string diff;
    for (const auto& kv : remembered_) {
        const auto it = now.find(kv.first);
        const std::string value = it == now.end() ? std::string("fehlt") : it->second;
        if (value != kv.second) diff += "\n    " + kv.first + ": vorher " + kv.second + ", jetzt " + value;
    }
    if (diff.empty() && !remembered_.empty()) {
        say("Zustand nach dem Laden wie vor dem Speichern");
        return Step::Done;
    }
    fail("Zustand nach dem Laden anders:" + diff);
    return Step::Failed;
}

Autopilot::Step Autopilot::run_step(AutopilotView& v, const RouteStep& s) {
    const std::string& verb = s.verb;
    if (verb == "step") {
        step_ = s.args[0];
        passed_ += (passed_.empty() ? "" : " ") + step_;
        return Step::Done;
    }
    if (verb == "limit") {
        section_limit_ = number(s, 0) * kHz;
        return Step::Done;
    }
    if (verb == "await") return step_await(v, s);
    if (verb == "click" || verb == "hero") return step_click(v, s);
    if (verb == "key") {
        key(s.args[0]);
        cooldown_ = 20;
        return Step::Done;
    }
    if (verb == "type") {
        Micro m;
        m.op = Micro::Op::Type;
        for (size_t i = 0; i < s.args.size(); ++i) m.text += (i ? " " : "") + s.args[i];
        queue_.push_back(m);
        cooldown_ = 10;
        return Step::Done;
    }
    if (verb == "answer") return step_answer(v, number(s, 0));
    if (verb == "close") return step_close(v);
    if (verb == "talk" || verb == "touch") return step_talk(v, s);
    if (verb == "open") return step_open(v, s);
    if (verb == "walk") return step_walk(v, number(s, 0), number(s, 1), s.args.size() > 2 ? number(s, 2) : 1);
    if (verb == "gate") return step_gate(v, s);
    if (verb == "march") return step_march(v, s);
    if (verb == "buy") return step_buy(v, s);
    if (verb == "area") return step_area(v, s);
    if (verb == "hunt") return step_hunt(v, s);
    if (verb == "loot") return step_loot(v, s);
    if (verb == "equip") return step_equip(v);
    if (verb == "wait") return waited(s) ? Step::Done : Step::Busy;
    if (verb == "shot") {
        if (!shot_dir_.empty()) {
            queue_.push_back(Micro());
            Micro m;
            m.op = Micro::Op::Shot;
            m.text = path_join(shot_dir_, s.args[0] + ".bmp");
            queue_.push_back(m);
        }
        return Step::Done;
    }
    if (verb == "wary") {
        const int away = s.args[0] == "on" ? kFoeReach : std::atoi(s.args[0].c_str());
        wary_ = (std::min)((std::max)(away, 0), kWidestBerth);
        return Step::Done;
    }
    if (verb == "protect") {
        protect_ = s.args[0] == "on";
        return Step::Done;
    }
    if (verb == "remember") {
        remembered_ = fingerprint(v);
        if (remembered_.empty()) {
            fail("kein Zustand zum Merken");
            return Step::Failed;
        }
        return Step::Done;
    }
    if (verb == "compare") return step_compare(v);
    if (verb == "expect") return step_expect(v, s);
    if (verb == "gap") {
        gap_.clear();
        for (const std::string& a : s.args) gap_ += (gap_.empty() ? "" : " ") + a;
        return Step::Done;
    }
    fail("unbekannter Befehl");
    return Step::Failed;
}

bool Autopilot::train(AutopilotView& v) {
    game::GameSession* session = v.session();
    const game::HeroCharacter& hero = session->character();
    // Every point goes where it makes him strongest in a fight (autopilot_gear.h).
    const int raise = best_skill(hero);
    const bool learn = !hero.learnable_skills().empty();
    const bool work = hero.attribute_points() > 0 || raise >= 0 || learn;
    const bool open = v.inventory_open();
    // Kommt dabei ein Gegner, macht er das Fenster zu und wehrt sich; weiter geht es später.
    if (training_ && attacker(*session, 3)) {
        float x = 0, y = 0;
        if (open && v.target("hud:close", x, y)) {
            click_at(x, y);
            cooldown_ = 10;
            return true;
        }
        training_ = false;
        return false;
    }
    if (!training_) {
        // Nur in Ruhe, und nicht in ein Fenster hinein, das die Route offen hat.
        if (!work || open || hero.level() == training_given_up_ || attacker(*session, 8)) return false;
        training_ = true;
        training_clicks_ = 0;
        say(format("Punkte verteilen auf Stufe %d: Attribute %d, Fertigkeiten %d, Wahl %d", hero.level(),
                   hero.attribute_points(), hero.skill_points(), hero.skills_to_learn()));
    }
    const bool give_up = ++training_clicks_ > 80;
    if (give_up && training_given_up_ != hero.level()) {
        training_given_up_ = hero.level();
        say("Punkte verteilen kommt nicht voran");
    }
    std::string target;
    if (!work || give_up) {
        if (!open) {
            training_ = false;
            say(format("Punkte verteilt, frei bleiben: Attribute %d, Fertigkeiten %d", hero.attribute_points(),
                       hero.skill_points()));
            return false;
        }
        target = "hud:close";
    } else if (!open) {
        target = "hud:points";
    } else if (v.showing_attributes() != (hero.attribute_points() > 0)) {
        target = "hud:header";
    } else if (hero.attribute_points() > 0) {
        target = format("hud:plus:%d", best_attribute(hero));
    } else if (v.learning_skill()) {
        target = format("hud:plus:%d", best_new_skill(hero));
    } else if (raise >= 0) {
        target = format("hud:plus:%d", raise);
    } else {
        target = format("hud:plus:%d", int(hero.sheet().skills.size()));
    }
    float x = 0, y = 0;
    if (v.target(target, x, y)) click_at(x, y);
    cooldown_ = 20;
    return true;
}

namespace {

// Steps in which he is on his way or busy in the world.
bool moves(const std::string& verb) {
    return verb == "walk" || verb == "march" || verb == "gate" || verb == "loot" || verb == "open" || verb == "talk" ||
           verb == "touch" || verb == "buy";
}

}  // namespace

bool Autopilot::drink(AutopilotView& v) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing || !session->has_combat() || !session->has_character())
        return false;
    const game::HeroCharacter& hero = session->character();
    // What the hardest blow of the last seconds took, the next ones may take again: a dragon needs more than a third.
    const int blow = (std::max)(0, health_ - hero.health());
    health_ = hero.health();
    if (blow >= blow_ || frames_ >= blow_until_) blow_ = blow, blow_until_ = frames_ + kBlowSeconds * kHz;
    if (frames_ < drink_after_ || session->combat().hero_dead()) return false;
    // A giant's first bite is not measured yet: with one near he reckons with the hardest it can deal.
    const int hardest = (std::max)(blow_, giant_blow(*session, 12));
    if (hero.health() >= drink_below(hero.max_health(), hardest)) return false;
    // Not at the merchant: step_buy counts the potions in the backpack.
    if (in->window_open() || in->portal_menu().open || in->trading() || healing_potions(hero.inventory()) == 0)
        return false;
    ++potions_;
    const game::Hero& h = session->game().hero();
    say(format("Heiltrank bei Leben %d von %d, %d Gegner bei %d,%d", hero.health(), hero.max_health(),
               pursuers(*session, 8), h.cell_x(), h.cell_y()));
    key("space");
    drink_after_ = frames_ + kHz / 2;
    cooldown_ = (std::max)(cooldown_, kHz / 2);
    return true;
}

bool Autopilot::interrupt(AutopilotView& v, const RouteStep& s) {
    // Filme mitten im Spiel (Kapitelfilme der Skripte) überspringt er mit Esc.
    if (v.state() == State::Movie && s.verb != "await") {
        key("esc");
        cooldown_ = 30;
        return true;
    }
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in || v.state() != State::Playing || !session->has_combat()) return false;
    const bool moving = moves(s.verb);
    const bool in_world = moving || s.verb == "hunt" || s.verb == "equip";
    if (s.verb == "wait" && waited(s)) return false;
    const bool waiting = s.verb == "wait";  // he drinks and strikes back, but leaves windows to the route
    // Hilfetexte, die unterwegs aufgehen, schließt er mit ihrem ersten Knopf.
    if (in->window_open() && in_world && s.verb != "talk") {
        say("Fenster unterwegs: " + in->window().dialog);
        click_dialog(v, 0);
        cooldown_ = kReadWindow;
        return true;
    }
    if (in->window_open()) return false;
    // Die Liste der Wegpunkte, auf deren Tor er tritt, schließt er: ein Klick zum Laufen soll keine Zeile treffen.
    // The same for the horse a dealer offers: a click on the way can hit it, and no way goes on behind that window.
    if ((in->portal_menu().open || in->horse_window_open()) && in_world) {
        say(in->horse_window_open() ? "Pferdefenster unterwegs: schließen" : "Wegpunkte unterwegs: schließen");
        key("esc");
        cooldown_ = 30;
        return true;
    }
    if (session->combat().hero_dead()) return in_world;  // liegt und steht von selbst wieder auf
    const game::HeroCharacter& hero = session->character();
    // A click into a crowd can put him on somebody's horse, and no door lets a rider in: down again.
    if (moving && !in->trading() && session->has_horses() && session->horses().riding()) {
        key("h");  // only counts while he stands
        cooldown_ = 60;
        return true;
    }
    // Punkte eines Aufstiegs; nicht beim Jagen, Anlegen und Ansprechen.
    const bool among_foes = wary_ && !tidy_open_ && !training_ && blocker(*session, kWokenBy, {});
    if (moving && s.verb != "talk" && !in->trading() && !among_foes && train(v)) return true;
    // Das Inventar, das er selbst zum Anlegen geöffnet hat, deckt die Welt zu: kommt ein Gegner, geht es zuerst zu.
    // The same at the merchant once he is attacked; what hangs on the pointer he still sells first.
    const bool shopping = s.verb == "buy" && v.inventory_open();
    if (shopping && hero.inventory().held()) return false;
    // Cells at which an enemy ends it: all he strikes back at below, else he clicks at an archer through the window.
    const int alarm = shopping || tidy_open_ ? kFoeSight : 0;
    if (moving && v.inventory_open() && alarm && attacker(*session, alarm)) {
        say("Gegner nah: das Inventar geht zu");
        key("i");
        tidy_open_ = false;
        if (shopping) st_.phase = st_.tries = 0;
        cooldown_ = 20;
        return true;
    }
    if ((moving || waiting) && frames_ >= foe_leave_until_) {
        // Whoever strikes a friend beside the way comes first, a friend who dies can end the quest (the abbess).
        uint32_t enemy = friends_foe(*session, kFriendReach, st_.refused);
        if (enemy && ++st_.attempts[enemy] > kFriendTries) {
            st_.refused.insert(enemy);
            enemy = 0;
        }
        // The weakest first, also one who strikes from farther off: a big one before him heals faster than he falls,
        // while the priests behind it wear him down.
        if (!enemy) enemy = attacker(*session, kFoeSight);
        // Kommt er nicht voran und ein Feind steht in der Nähe, der ihn nicht angreift: der verstellt den Weg.
        if (!enemy && st_.stuck >= 3 && s.verb != "talk" && s.verb != "touch") {
            enemy = blocker(*session, 5, st_.refused);
            if (enemy && ++st_.attempts[enemy] > 60) {
                st_.refused.insert(enemy);
                say(format("Kreatur %u verstellt den Weg und ließ sich nicht besiegen", enemy));
                enemy = 0;
            }
        }
        // Given up on as a blocker, yet it keeps striking from one cell beyond reach and he does not get past (a big
        // spider): back at it, else he stands there for good.
        if (!enemy && st_.stuck >= 3 && s.verb != "talk" && s.verb != "touch") {
            const uint32_t striker = attacker(*session, 5);
            if (st_.refused.count(striker)) enemy = striker;
        }
        if (enemy) {
            if (session->combat().arts().playing()) {  // eine Kunst wird gespielt: nichts dazwischen klicken (geht er
                                                       // noch hin, gibt ein Klick sie auf)
                cooldown_ = 10;
                return true;
            }
            if (moving && blows_in_vain(*session, enemy)) return false;
            if (use_art(v, enemy)) return true;
            const game::HeroFight& hf = session->combat().hero();
            if (hf.target != enemy || hf.phase == game::HeroFight::Phase::Idle) attack_click(v, enemy);
            cooldown_ = 20;
            return true;
        }
    }
    // In Ruhe, wie ein Spieler nebenbei: Beute, die sich lohnt, einsammeln und Besseres anlegen.
    const bool roam = s.verb == "walk" || s.verb == "march" || s.verb == "gate" || s.verb == "open";
    if (tidy_open_ && !roam && v.inventory_open()) {  // ein Schritt, der das Fenster nicht will
        key("i");
        tidy_open_ = false;
        cooldown_ = 20;
        return true;
    }
    if (!roam || in->trading() || training_ || attacker(*session, 8)) return false;
    if (scavenge(v)) return true;
    return !among_foes && (tidy(v) || (!friends_foe(*session, kFriendNear, {}) && rest(hero)));
}

bool Autopilot::rest(const game::HeroCharacter& hero) {
    const int percent = hero.health() * 100 / (std::max)(1, hero.max_health());
    if (percent >= (resting_ ? kRestUntil : kRestBelow)) {
        resting_ = 0;
        return false;
    }
    if (resting_ > kRestSeconds * kHz) return false;  // he does not recover here: go on
    constexpr int kPause = 30;
    resting_ += kPause;
    rested_ += kPause;
    section_limit_ += kPause;  // resting does not count against the limit of the section
    still_since_ = frames_;
    rest_until_ = frames_ + kPause;
    cooldown_ = kPause;
    return true;
}

bool Autopilot::waited(const RouteStep& s) {
    if (!st_.since) st_.since = frames_;
    return frames_ - st_.since >= uint64_t(number(s, 0)) * kHz;
}

bool Autopilot::blows_in_vain(const game::GameSession& s, uint32_t enemy) {
    const auto* fight = s.combat().fight(enemy);
    if (!fight) return false;  // not in a fight yet
    const int health = fight->health;
    if (enemy == foe_ && health < foe_health_) st_.attempts[enemy] = 0;  // a blow landed: he is not hopeless
    if (enemy != foe_ || health < foe_health_) foe_blows_ = 0;
    foe_ = enemy;
    foe_health_ = health;
    // He clicks three times a second, a heavy weapon needs two for one blow.
    if (++foe_blows_ <= (std::max)(kVainBlows, int(kVainStrikes * 3 * s.combat().hero().strike_len))) return false;
    say(format("Kreatur %u ist von hier nicht zu treffen: weiter", enemy));
    foe_blows_ = 0;
    foe_leave_until_ = frames_ + kWalkOn;
    ++foe_side_;
    return true;
}

bool Autopilot::use_art(AutopilotView& v, uint32_t enemy) {
    game::GameSession* session = v.session();
    if (!session || !session->has_combat() || !session->has_character() || session->combat().hero_dead()) return false;
    const game::HeroCharacter& hero = session->character();
    const game::HeroArts& arts = session->combat().arts();
    const int n = (std::min)(5, game::art_slot_count(hero));
    const auto* foe = session->combat().fight(enemy);
    const int health = foe ? foe->health : 0;
    if (art_try_.id && art_try_.enemy == enemy) {  // what the last art did to him
        art_try_.vain = health < art_try_.health ? 0 : art_try_.vain + 1;
        if (art_try_.vain >= kVainArts) {  // nothing, again: the weapon has its turn for a while
            art_rest_[art_try_.id] = frames_ + kArtRest;
            art_try_.vain = 0;
        }
        art_try_.id = 0;
    }
    // Der gewählte Platz zuerst, dann die übrigen: so wechselt er den Platz nur, wenn dort eine Kunst wartet.
    for (int k = 0; k < n; ++k) {
        const int i = (hero.art_bar().selected + k) % n;
        const int id = hero.art_bar().ids[i];
        // Die Wandlung der Vampirin (1022 in die Nacht-, 1023 in die Tagesform) greift niemanden an.
        // Nor 1013: the thrown weapon lies on the ground until somebody fetches it.
        if (!id || id == 1013 || id == 1022 || id == 1023 || game::art_style(id) == game::ArtStyle::None ||
            !arts.ready(uint16_t(id)))
            continue;
        const auto rest = art_rest_.find(id);
        if (rest != art_rest_.end() && frames_ < rest->second) continue;
        if (hero.art_bar().selected != i) {
            float x = 0, y = 0;
            if (!v.target(format("hud:art:%d", i), x, y)) continue;
            click_at(x, y);
            cooldown_ = 10;
            return true;
        }
        art_rest_[id] = frames_ + 3 * kHz;  // ein Versuch alle 3 s, auch wenn der Befehl abgelehnt wird
        ++arts_used_;
        art_try_ = ArtTry{id, enemy, health, art_try_.enemy == enemy ? art_try_.vain : 0};
        attack_click(v, enemy, true);
        cooldown_ = 20;
        return true;
    }
    return false;
}

bool Autopilot::scavenge(AutopilotView& v) {
    game::GameSession* session = v.session();
    const interact::Interaction* in = v.interaction();
    if (!session || !in) return false;
    const game::Hero& h = session->game().hero();
    if (scav_target_) {
        if (!in->ground_item(scav_target_)) {  // aufgehoben
            scav_target_ = 0;
            return false;
        }
        if (frames_ - scav_since_ < 3 * uint64_t(kHz)) {  // er ist noch unterwegs dorthin
            cooldown_ = 20;
            return true;
        }
        scav_target_ = 0;
    }
    if (v.inventory_open()) return false;  // the click would land in the backpack and pick something up
    uint32_t target = 0;
    int best = kLootReach;
    for (const interact::GroundItem& g : in->ground_items()) {
        if (g.scripted || g.quest || scav_tries_[g.object] >= 3) continue;
        const game::WorldObject* o = object_by_id(*session, g.object);
        if (!o || o->floor != h.floor) continue;
        const int d = cells(o->cx, o->cy, h.cell_x(), h.cell_y());
        if (d >= best) continue;
        if (worth_taking(session->character(), g.item)) best = d, target = g.object;
        if (frames_ >= sort_next_ && wants_sorting(session->character(), g.item)) sort_due_ = true;
    }
    if (!target) return false;
    ++scav_tries_[target];
    scav_target_ = target;
    scav_since_ = frames_;
    ++scavenged_;
    use_click(v, target);
    cooldown_ = 30;
    return true;
}

bool Autopilot::tidy(AutopilotView& v) {
    game::GameSession* session = v.session();
    if (!session || !session->has_character()) return false;
    const game::HeroCharacter& hero = session->character();
    const game::HeroInventory& inv = hero.inventory();
    const bool open = v.inventory_open();
    if (open && !tidy_open_) return false;  // das Fenster gehört der Route
    uint32_t pick = 0;
    for (const auto& kv : inv.items()) {
        const game::InventoryItem& it = kv.second;
        if (inv.place_of(kv.first) != game::ItemPlace::Backpack || tidy_tries_[kv.first] >= 3) continue;
        const bool rune = it.category == rules::cat::Rune;
        if (rune ? game::HeroInventory::may_use(it, hero.requirements()) == game::InventoryResult::Ok
                 : is_upgrade(hero, it) && room_for_worn(hero, it))
            pick = kv.first;
    }
    float x = 0, y = 0;
    if (!pick && sort_due_ && open) {
        if (v.target("hud:sort", x, y)) click_at(x, y);
        sort_due_ = false;
        sort_next_ = frames_ + kSortPause;
        cooldown_ = 30;
        return true;
    }
    if (!pick && !sort_due_) {
        if (!open) return false;
        key("i");  // fertig: das Fenster wieder zu
        tidy_open_ = false;
        cooldown_ = 20;
        return true;
    }
    if (!open) {
        key("i");
        tidy_open_ = true;
        cooldown_ = 30;
        return true;
    }
    const rules::GridItem* g = inv.backpack().find(pick);
    if (!g || !v.target(format("hud:cell:%d:%d", g->x, g->y), x, y)) {
        tidy_tries_[pick] = 3;
        return true;
    }
    const bool rune = inv.item(pick)->category == rules::cat::Rune;
    say(format("%s: Typ %u", rune ? "Rune lesen" : "anlegen", inv.item(pick)->type));
    ++tidy_tries_[pick];
    right_click_at(x, y);
    cooldown_ = 30;
    return true;
}

bool Autopilot::leave_menu(AutopilotView& v, const RouteStep& s) {
    static const std::set<std::string> needs_game = {"walk",  "march", "gate", "loot",  "open",  "talk",
                                                     "touch", "buy",   "hunt", "equip", "close", "area"};
    const State now = v.state();
    if ((now != State::GameMenu && now != State::Menu) || !needs_game.count(s.verb)) return false;
    constexpr int kMenuTries = 5;
    if (now == State::Menu || ++st_.menus > kMenuTries) {
        fail(format("\"%s\" braucht das laufende Spiel, offen ist: %s", s.text().c_str(), state_name(now)));
        return true;
    }
    say("Spielmenü unterwegs: schließen" + (clicks_.empty() ? std::string() : ", letzter Klick: " + clicks_.back()));
    key("esc");
    cooldown_ = 30;
    return true;
}

ScriptFrame Autopilot::frame(AutopilotView& v) {
    out_ = ScriptFrame();
    if (result_ != AutopilotResult::Running) {
        out_.quit = true;
        return out_;
    }
    ++frames_;
    const bool film = v.state() == State::Movie;
    if (film && !film_runs_) ++films_;
    film_runs_ = film;
    // Die eine Hilfe und was der Bericht zählt.
    game::GameSession* session = v.session();
    if (session && session->has_combat()) {
        session->combat().set_hero_protected(protect_);
        if (const int n = session->combat().take_hero_saves()) {
            helps_ += n;
            const game::Hero& h = session->game().hero();
            say(format(
                "Hilfe: Unverwundbarkeit hat den Tod verhindert (%d), Heiltränke im Rucksack: %d, %d Gegner bei %d,%d",
                helps_, session->has_character() ? healing_potions(session->character().inventory()) : 0,
                pursuers(*session, 8), h.cell_x(), h.cell_y()));
        }
        const bool dead = session->combat().hero_dead();
        if (dead && !dead_seen_) {
            ++deaths_;
            const game::Hero& h = session->game().hero();
            say(format(
                "der Held ist gefallen bei %d,%d (%s)", h.cell_x(), h.cell_y(),
                index_ < sections_[section_].steps.size() ? sections_[section_].steps[index_].text().c_str() : ""));
        }
        dead_seen_ = dead;
    }

    auto emit = [&]() {
        out_.pointer = mx_ >= 0;
        out_.mouse_x = mx_;
        out_.mouse_y = my_;
        out_.left = left_;
        out_.right = right_;
        return out_;
    };

    if (frames_ - section_start_ > uint64_t(section_limit_)) {
        const RouteSection& sec = sections_[section_];
        const std::string at = index_ < sec.steps.size() ? sec.steps[index_].text() : std::string("Ende");
        say("Zeitgrenze des Abschnitts " + sec.name + " bei \"" + at + "\"");
        error_ = "Zeitgrenze";
    }

    while (error_.empty()) {
        if (!queue_.empty()) {
            const Micro m = queue_.front();
            queue_.pop_front();
            switch (m.op) {
                case Micro::Op::Look:
                    out_.look = true;
                    break;
                case Micro::Op::Move:
                    mx_ = m.x, my_ = m.y, left_ = false;
                    break;
                case Micro::Op::Press:
                    left_ = true;
                    break;
                case Micro::Op::Release:
                    left_ = false;
                    break;
                case Micro::Op::PressRight:
                    right_ = true;
                    break;
                case Micro::Op::ReleaseRight:
                    right_ = false;
                    break;
                case Micro::Op::Key:
                    out_.esc = m.text == "esc";
                    out_.enter = m.text == "enter";
                    out_.space = m.text == "space";
                    out_.key_i = m.text == "i";
                    out_.key_c = m.text == "c";
                    out_.key_h = m.text == "h";
                    break;
                case Micro::Op::Type:
                    out_.typed = m.text;
                    break;
                case Micro::Op::Aim: {
                    float x = 0, y = 0;
                    const bool aimed = m.aim(x, y);
                    if (aimed && v.over_pages(x, y)) {
                        ++aim_misses_;  // dort läge das Fenster über der Welt: kein Klick, der nächste Versuch kommt
                                        // später
                    } else if (aimed) {
                        mx_ = x, my_ = y, left_ = false, right_ = false;
                        const AutopilotPick k = v.pick(x, y);
                        clicks_.push_back(format("Bild %llu: %s auf %.0f,%.0f (Kreatur %u, Objekt %u, Gegner %u)",
                                                 static_cast<unsigned long long>(frames_), m.right ? "rechts" : "links",
                                                 x, y, k.creature, k.object, k.enemy));
                        if (clicks_.size() > 8) clicks_.pop_front();
                        Micro press, release;
                        press.op = m.right ? Micro::Op::PressRight : Micro::Op::Press;
                        release.op = m.right ? Micro::Op::ReleaseRight : Micro::Op::Release;
                        queue_.push_front(release);
                        queue_.push_front(press);
                    }
                    break;
                }
                case Micro::Op::Shot:
                    out_.shots.push_back(m.text);
                    out_.look = true;
                    break;
            }
            return emit();
        }
        // "await" wartet ohne Pause davor: das Laden dauert nach der Uhr verschieden lang, und "compare" liest
        // danach den Stand, bevor die Spielzeit läuft.
        const RouteSection& now = sections_[section_];
        const bool waiting = index_ < now.steps.size() && now.steps[index_].verb == "await";
        // Also in the pause after a click: the next blow does not wait for it.
        if (drink(v)) return emit();
        if (cooldown_ > 0 && !waiting) {
            --cooldown_;
            return emit();
        }
        const RouteSection& sec = sections_[section_];
        if (index_ >= sec.steps.size()) {
            std::string print;
            for (const auto& kv : fingerprint(v)) print += kv.first + "=" + kv.second + ";";
            if (print.empty())
                say(format("Abschnitt %s fertig (%s)", sec.name.c_str(), passed_.c_str()));
            else
                say(format("Abschnitt %s fertig (%s), Spielzeit %.2f s, Prüfsumme %08x", sec.name.c_str(),
                           passed_.c_str(), session ? session->time() : 0.0, fnv(print)));
            if (!gap_.empty()) {
                say("die vermerkte Lücke ist geschlossen, Zeile \"gap\" entfernen: " + gap_);
                finish(AutopilotResult::GapClosed);
                return emit();
            }
            const bool stop = !stop_after_.empty() && sec.name == stop_after_;
            passed_.clear();
            index_ = 0;
            st_ = StepState();
            section_start_ = frames_;
            section_limit_ = 300 * kHz;
            supply_runs_here_ = 0;
            if (++section_ >= sections_.size() || stop) {
                section_ = 0;
                finish(AutopilotResult::Done);
                return emit();
            }
            v.section_begins(sections_[section_].name);
            continue;
        }
        const RouteStep& s = sec.steps[index_];
        // Steht der Held 40 s still, obwohl der Schritt ihn bewegen soll: Lage in den Bericht (zur Fehlersuche).
        if (session && session->has_character() && v.state() == State::Playing) {
            const game::Hero& h = session->game().hero();
            // The click on a plinth can walk him onto the portal it opens (41_herz): the steps left on the other side
            // would hold him for ever where no portal leads back.
            const interact::Interaction* in = v.interaction();
            const size_t gate = still_x_ < 0 || !errand_.verb.empty()
                                    ? index_
                                    : gate_taken_early(sec, index_, {still_x_, still_y_, h.floor}, h.cell());
            game::CellPos back;
            if (gate != index_ && !(in && MarchDoors(*session, *in).portal_near(h.cell(), kPortalReach, back))) {
                say(format("already through \"%s\" during \"%s\"", sec.steps[gate].text().c_str(), s.text().c_str()));
                index_ = gate;
                st_ = StepState();
                still_x_ = h.cell_x(), still_y_ = h.cell_y(), still_since_ = frames_;
                continue;
            }
            const bool travels = s.verb == "walk" || s.verb == "march" || s.verb == "gate" || s.verb == "open";
            if (h.cell_x() != still_x_ || h.cell_y() != still_y_ || !travels) {
                still_x_ = h.cell_x(), still_y_ = h.cell_y(), still_since_ = frames_;
            } else if (frames_ - still_since_ >= 40 * uint64_t(kHz)) {
                still_since_ = frames_;
                say("Stillstand bei Schritt \"" + s.text() + "\"");
                dump(v);
            }
        }
        if (leave_menu(v, s)) return emit();
        start_errand(v, s);
        if (!errand_.verb.empty()) {
            // The limit is for the way there: an open shop is finished, else a sold thing stays on the pointer and
            // the window covers the world.
            if (frames_ - errand_since_ > errand_limit_ && !v.inventory_open()) {
                end_errand(v, Step::Failed);
            } else if (!interrupt(v, errand_)) {
                const Step e = run_step(v, errand_);
                if (e != Step::Busy) end_errand(v, e);
            }
            return emit();
        }
        if (interrupt(v, s)) return emit();
        // A march to a teleporter can carry him through it before it counts as arrived: then it is done, and the
        // gate after it finds him on the other side.
        const bool through = s.verb == "march" && session && session->has_character() &&
                             index_ + 1 < sec.steps.size() &&
                             beyond_gate(session->game().hero().cell(), sec.steps[index_ + 1]);
        const Step r = through ? Step::Done : run_step(v, s);
        if (r == Step::Busy) return emit();
        if (r == Step::Done) {
            log_line("Autopilot %s:%d %s", sec.name.c_str(), s.line, s.text().c_str());
            ++index_;
            films_before_ = films_;
            films_ = 0;
            st_ = StepState();
        }
    }

    const RouteSection& sec = sections_[section_];
    const std::string where =
        index_ < sec.steps.size()
            ? format("%s Zeile %d \"%s\"", sec.name.c_str(), sec.steps[index_].line, sec.steps[index_].text().c_str())
            : sec.name;
    say("Hänger in " + where + ": " + error_);
    if (!gap_.empty()) say("bekannte Lücke: " + gap_);
    dump(v);
    if (!shot_dir_.empty()) out_.shots.push_back(path_join(shot_dir_, "haenger.bmp"));
    out_.look = true;
    finish(gap_.empty() ? AutopilotResult::Stuck : AutopilotResult::KnownGap);
    return emit();
}

}  // namespace sacred::flow
