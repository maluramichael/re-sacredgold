#include "game/actors.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "gamedata/creatures.h"
#include "gamedata/items.h"

namespace sacred::game {
namespace {

std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

template <typename T>
T* by_id(std::vector<T>& v, uint32_t id) {
    // Kennungen steigen in Erzeugungsreihenfolge, compact() erhält die Reihenfolge.
    auto it = std::lower_bound(v.begin(), v.end(), id, [](const T& a, uint32_t k) { return a.id < k; });
    return it != v.end() && it->id == id && !it->gone ? &*it : nullptr;
}

}  // namespace

const char* origin_name(Origin o) {
    switch (o) {
        case Origin::Start:
            return "Startskript";
        case Origin::Init:
            return "Init";
        case Origin::Enter:
            return "Enter";
        case Origin::Fill:
            return "FillSector";
        case Origin::Script:
            return "Skript";
    }
    return "?";
}

ActorTypes::ActorTypes(const ItemTable& items, const CreatureTable& creatures, double game_speed)
    : items_(items), creatures_(creatures), game_speed_(game_speed) {}

const ActorType& ActorTypes::get(int32_t type) {
    auto it = cache_.find(type);
    if (it != cache_.end()) return it->second;
    ActorType t;
    t.type = type;
    if (type > 0 && size_t(type) < items_.size()) {
        const ItemType& it2 = items_[size_t(type)];
        t.used = it2.used;
        t.model = it2.name();
        t.category = it2.category();
        t.angle = it2.angle();
        t.texture = it2.texture();
        if (it2.hit_size()) t.hit_size = it2.hit_size();
    }
    if (type > 0) {
        if (const CreatureRecord* c = creatures_.find(uint32_t(type))) {
            t.has_record = true;
            t.creature_class = c->creature_class;
            t.no_shadow = (c->flags & 0x10) != 0;
            if (c->speed_walk) t.speed_walk = c->speed_walk;
            if (c->speed_run) t.speed_run = c->speed_run;
        }
    }
    return cache_.emplace(type, std::move(t)).first->second;
}

uint32_t creature_mode_flags(const std::vector<uint8_t>& tags, int* hostile) {
    uint32_t mode = 0, extra = 0;
    bool have_mode = false;
    for (uint8_t t : tags) {
        uint32_t m = 0xFFFFFFFFu;
        switch (t) {
            case 0x12:
                m = 0x1;
                break;
            case 0x13:
                m = 0x2;
                break;
            case 0x14:
                m = 0x0;
                break;
            case 0x2B:
                m = 0x8;
                break;
            case 0x2E:
                m = 0x10;
                break;
            case 0x30:
                m = 0x20;
                break;
            case 0x2F:
            case 0x31:
                m = 0x40;
                break;
            case 0x32:
                m = 0x80;
                break;
            case 0x42:
                m = 0x400;
                break;
            case 0x43:
                m = 0x800;
                break;
            case 0x44:
                m = 0x1000;
                break;
            case 0x46:
                m = 0x4000;
                break;
            case 0x4C:
                m = 0x8000;
                break;
            case 0x45:
                extra |= 0x2000;
                break;
            case 0x50:
                extra |= 0x10000;
                break;
            case 0x74:
                extra |= 0x8000000;
                break;
            case 0x85:
                mode = 0;
                have_mode = false;
                extra |= 0x2000000;
                break;
            case 0x8A:
                mode = 0;
                have_mode = false;
                extra |= 0x10000000;
                break;
            case 0x08:
                if (hostile) *hostile = 1;
                break;
            case 0x0E:
                if (hostile) *hostile = 0;
                break;
            default:
                break;
        }
        if (m != 0xFFFFFFFFu) {
            mode = m;  // die letzte Modusmarke gilt
            have_mode = true;
        }
    }
    (void)have_mode;
    return mode | extra;
}

bool side_hostile(uint32_t side) {
    return side == 2 || side == 5 || (side >= 8 && side <= 15);
}

uint32_t fill_animal_flags(int32_t t) {
    // docs/re/ai.md (0x480D40): 0x40 für Wölfe, Krähen, Fledermäuse, den ersten Hasen, Hirsche, Bären, Stiere,
    // Wildschweine; 0x10 für Schweine, Kühe, Schafe, Pferde, Hühner.
    if (t == 512 || (t >= 567 && t <= 570) || t == 513 || t == 589 || t == 590 || t == 514 || t == 515 ||
        (t >= 594 && t <= 596) || t == 516 || (t >= 530 && t <= 533) || (t >= 536 && t <= 538) || t == 540 ||
        t == 541 || t == 543 || t == 545)
        return 0x40;
    if ((t >= 520 && t <= 528) || t == 544 || (t >= 550 && t <= 558) || (t >= 560 && t <= 563) || t == 565 || t == 566)
        return 0x10;
    return 0;
}

void heading_to_grid(double degrees, double& dx, double& dy) {
    const double r = degrees * 3.14159265358979323846 / 180.0;
    const double c = std::cos(r), s = std::sin(r);
    dx = c + 2 * s;
    dy = 2 * s - c;
    const double l = std::sqrt(dx * dx + dy * dy);
    if (l > 1e-9) {
        dx /= l;
        dy /= l;
    } else {
        dx = dy = 1;
    }
}

double screen_angle_between(double ax, double ay, double bx, double by) {
    // Umkehrung von heading_to_grid: Bildschirm = ((x - y) / 2, (x + y) / 4).
    const double sax = (ax - ay) / 2, say = (ax + ay) / 4, sbx = (bx - by) / 2, sby = (bx + by) / 4;
    const double la = std::sqrt(sax * sax + say * say), lb = std::sqrt(sbx * sbx + sby * sby);
    if (la < 1e-9 || lb < 1e-9) return 0;
    return std::acos((std::max)(-1.0, (std::min)(1.0, (sax * sbx + say * sby) / (la * lb))));
}

void hire(Creature& c, Follow kind) {
    c.flags = (c.flags & 0xEFF62000u) | (kind == Follow::Fighter ? kFollowFighter : kFollowCompanion);
    c.flags_set = true;
    c.hostile = false;
}

void dismiss(Creature& c) {
    if ((c.flags & kFollowMask) == 0) return;
    c.flags &= ~(kFollowMask | 0x20000000u);
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    if (std::hypot(c.x - c.home_x, c.y - c.home_y) > 600.0) {
        c.home_x = c.x;
        c.home_y = c.y;
        c.home_floor = c.floor;
    }
}

bool survives_death(const std::string& function) {
    if (function.size() < 4) return false;
    const char* p = "wegw";
    for (int i = 0; i < 4; ++i)
        if (std::tolower(static_cast<unsigned char>(function[size_t(i)])) != p[i]) return false;
    return true;
}

Creature& Population::add_creature(Creature c) {
    c.id = next_id_++;
    if (!c.name.empty()) creature_names_[lower(c.name)] = c.id;
    creatures_.push_back(std::move(c));
    return creatures_.back();
}

WorldObject& Population::add_object(WorldObject o) {
    o.id = next_id_++;
    if (!o.name.empty()) object_names_[lower(o.name)] = o.id;
    objects_.push_back(std::move(o));
    return objects_.back();
}

Creature* Population::find_creature(const std::string& name) {
    auto it = creature_names_.find(lower(name));
    return it == creature_names_.end() ? nullptr : by_id(creatures_, it->second);
}

WorldObject* Population::find_object(const std::string& name) {
    auto it = object_names_.find(lower(name));
    return it == object_names_.end() ? nullptr : by_id(objects_, it->second);
}

int Population::remove_named(const std::string& name) {
    int n = 0;
    const std::string key = lower(name);
    for (Creature& c : creatures_)
        if (!c.gone && !c.name.empty() && lower(c.name) == key) {
            c.gone = true;
            ++n;
        }
    for (WorldObject& o : objects_)
        if (!o.gone && !o.name.empty() && lower(o.name) == key) {
            o.gone = true;
            ++n;
        }
    return n;
}

int Population::remove_living_group(int32_t group) {
    int n = 0;
    for (Creature& c : creatures_)
        if (!c.gone && !c.dead && c.group == group) {
            c.gone = true;
            ++n;
        }
    return n;
}

int Population::remove_sector_transients(int sx, int sy) {
    int n = 0;
    for (Creature& c : creatures_)
        if (!c.gone && !c.follows() && (c.origin == Origin::Enter || c.origin == Origin::Fill) && c.sector_x() == sx &&
            c.sector_y() == sy) {
            c.gone = true;
            ++n;
        }
    for (WorldObject& o : objects_)
        if (!o.gone && (o.origin == Origin::Enter || o.origin == Origin::Fill) && o.sector_x() == sx &&
            o.sector_y() == sy) {
            o.gone = true;
            ++n;
        }
    return n;
}

void Population::compact() {
    creatures_.erase(std::remove_if(creatures_.begin(), creatures_.end(), [](const Creature& c) { return c.gone; }),
                     creatures_.end());
    objects_.erase(std::remove_if(objects_.begin(), objects_.end(), [](const WorldObject& o) { return o.gone; }),
                   objects_.end());
}

void Population::restore(std::vector<Creature> creatures, std::vector<WorldObject> objects, uint32_t next_id) {
    creatures_ = std::move(creatures);
    objects_ = std::move(objects);
    next_id_ = next_id;
    creature_names_.clear();
    object_names_.clear();
    for (const Creature& c : creatures_)
        if (!c.gone && !c.name.empty()) creature_names_[lower(c.name)] = c.id;
    for (const WorldObject& o : objects_)
        if (!o.gone && !o.name.empty()) object_names_[lower(o.name)] = o.id;
}

size_t Population::living_creatures() const {
    size_t n = 0;
    for (const Creature& c : creatures_) n += c.gone ? 0 : 1;
    return n;
}

size_t Population::present_objects() const {
    size_t n = 0;
    for (const WorldObject& o : objects_) n += o.gone ? 0 : 1;
    return n;
}

size_t Population::count(Origin origin, bool creatures) const {
    size_t n = 0;
    if (creatures) {
        for (const Creature& c : creatures_) n += (!c.gone && c.origin == origin) ? 1 : 0;
    } else {
        for (const WorldObject& o : objects_) n += (!o.gone && o.origin == origin) ? 1 : 0;
    }
    return n;
}

}  // namespace sacred::game
