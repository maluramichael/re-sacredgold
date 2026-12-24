#include "interact/triggers.h"

#include <algorithm>
#include <cctype>

namespace sacred::interact {

std::string TriggerSet::lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

uint64_t TriggerSet::cell_key(int cx, int cy, int floor) {
    const int f = floor <= 1 ? 0 : floor;  // Boden und Stockwerk 1 gleich (vermutet, siehe Kopf)
    return (uint64_t(uint32_t(cx)) << 24) ^ (uint64_t(uint32_t(cy)) << 4) ^ uint64_t(f & 15);
}

ScriptTrigger* TriggerSet::find(const std::string& name) {
    auto it = by_name_.find(lower(name));
    return it == by_name_.end() ? nullptr : &triggers_[it->second];
}

const ScriptTrigger* TriggerSet::find(const std::string& name) const {
    auto it = by_name_.find(lower(name));
    return it == by_name_.end() ? nullptr : &triggers_[it->second];
}

ScriptTrigger& TriggerSet::ensure(const std::string& name) {
    const std::string k = lower(name);
    auto it = by_name_.find(k);
    if (it != by_name_.end()) return triggers_[it->second];
    ScriptTrigger t;
    t.name = name;
    by_name_[k] = triggers_.size();
    triggers_.push_back(t);
    return triggers_.back();
}

void TriggerSet::create(const script::Record& r) {
    const script::Operand* n = r.find(0x01);
    if (!n || n->s.empty()) return;
    ScriptTrigger& t = ensure(n->s);
    t.created = true;
    t.state = 0;
    for (const script::Operand& o : r.operands) {
        switch (o.tag) {
            case 0x28:
                t.kind = uint8_t(o.v[0]);
                break;
            case 0x26:
                t.state |= 1;
                break;
            case 0x27:
                t.state &= uint16_t(0xFFFEu);
                break;
            case 0x2C:
                t.state = uint16_t((t.state & 0xFFFEu) | 0x8000u);
                break;
            case 0x2D:
                t.state &= uint16_t(0x7FFFu);
                break;
            default:
                break;
        }
    }
    ++stats_.created;
}

void TriggerSet::patch(const script::Record& r) {
    const script::Operand* n = r.find(0x01);
    if (!n || n->s.empty()) return;
    ScriptTrigger& t = ensure(n->s);
    const size_t idx = size_t(&t - triggers_.data());
    for (const script::Operand& o : r.operands) {
        if (o.tag != 0x2A || o.truncated) continue;
        const game::CellPos c{o.v[0], o.v[1], o.v[2] < 0 ? 0 : o.v[2]};
        t.cells.push_back(c);
        const uint64_t key = cell_key(c.x, c.y, c.floor);
        cells_[key] = idx;
        cell_filter_.set(CellHash{}(key) % cell_filter_.size());
        ++stats_.patched_cells;
    }
}

bool TriggerSet::set_state(const script::Record& r, uint16_t* building_word, game::CellPos* cell) {
    uint16_t w = 0;
    for (const script::Operand& o : r.operands) {
        switch (o.tag) {
            case 0x06:
            case 0x2C:
                w = uint16_t((w | 0x8000u) & 0xFFFEu);
                break;
            case 0x07:
            case 0x2D:
                w &= uint16_t(0x7FFFu);
                break;
            case 0x0F:
            case 0x26:
                w |= 1;
                break;
            case 0x10:
            case 0x27:
                w &= uint16_t(0xFFFEu);
                break;
            case 0x0B:
                w = uint16_t(o.v[0]);
                break;
            default:
                break;
        }
    }
    if (const script::Operand* p = r.find(0x04)) {
        if (!p->named && building_word && cell) {
            *building_word = w;
            *cell = game::CellPos{p->v[0], p->v[1], p->v[2]};
            return false;
        }
    }
    const script::Operand* n = r.find(0x01);
    if (!n || n->s.empty()) return true;
    ensure(n->s).state = w;
    ++stats_.state_changes;
    return true;
}

bool TriggerSet::set_open(const std::string& name, bool open) {
    ScriptTrigger* t = find(name);
    if (!t) return false;
    if (open) {
        if (t->barred()) return false;
        t->state |= 1;
    } else {
        t->state &= uint16_t(0xFFFEu);
    }
    ++stats_.state_changes;
    return true;
}

void TriggerSet::set_barred(const std::string& name, bool barred) {
    ScriptTrigger& t = ensure(name);
    if (barred)
        t.state |= 0x8000;
    else
        t.state &= uint16_t(0x7FFFu);
    ++stats_.state_changes;
}

void TriggerSet::add_box(const std::string& name, const script::ScriptPosition& a, const script::ScriptPosition& b,
                         bool has_b) {
    if (!a.valid || name.empty()) return;
    const script::ScriptPosition& c = has_b && b.valid ? b : a;
    const int x0 = (std::min)(a.x, c.x), x1 = (std::max)(a.x, c.x);
    const int y0 = (std::min)(a.y, c.y), y1 = (std::max)(a.y, c.y);
    const int layer = a.layer <= 1 ? 0 : a.layer;
    // Am Sektorrand geteilt, jedes Stück in die Liste seines Sektors (0x63C970).
    for (int sy = y0 >> 6; sy <= (y1 >> 6); ++sy)
        for (int sx = x0 >> 6; sx <= (x1 >> 6); ++sx) {
            TriggerBox box;
            box.name = name;
            box.x0 = (std::max)(x0, sx * 64);
            box.x1 = (std::min)(x1, sx * 64 + 63);
            box.y0 = (std::max)(y0, sy * 64);
            box.y1 = (std::min)(y1, sy * 64 + 63);
            box.layer = layer;
            boxes_[sy * 128 + sx].push_back(box);
            ++stats_.boxes;
        }
}

void TriggerSet::remove_boxes(const std::string& name, bool around, int cx, int cy) {
    const std::string k = lower(name);
    auto drop = [&](std::vector<TriggerBox>& v) {
        for (size_t i = 0; i < v.size();) {
            if (lower(v[i].name) == k) {
                v[i] = v.back();  // der letzte rückt nach (0x63CB10)
                v.pop_back();
                ++stats_.boxes_removed;
            } else {
                ++i;
            }
        }
    };
    if (!around) {
        for (auto& kv : boxes_) drop(kv.second);
        return;
    }
    const int sx = cx >> 6, sy = cy >> 6;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            auto it = boxes_.find((sy + dy) * 128 + (sx + dx));
            if (it != boxes_.end()) drop(it->second);
        }
}

void TriggerSet::bind(const std::string& name, int function) {
    if (name.empty() || function <= 0) return;
    std::vector<int>& v = bound_[lower(name)];
    if (std::find(v.begin(), v.end(), function) == v.end()) v.push_back(function);
    ++stats_.bindings;
}

const TriggerBox* TriggerSet::box_at(int cx, int cy, int floor) const {
    auto it = boxes_.find(sector_key(cx, cy));
    if (it == boxes_.end()) return nullptr;
    const int layer = floor <= 1 ? 0 : floor;
    for (const TriggerBox& b : it->second)
        if (b.layer == layer && cx >= b.x0 && cx <= b.x1 && cy >= b.y0 && cy <= b.y1) return &b;
    return nullptr;
}

const std::vector<int>* TriggerSet::functions(const std::string& name) const {
    auto it = bound_.find(lower(name));
    return it == bound_.end() ? nullptr : &it->second;
}

const ScriptTrigger* TriggerSet::cell_trigger(int cx, int cy, int floor) const {
    const uint64_t key = cell_key(cx, cy, floor);
    if (!cell_filter_.test(CellHash{}(key) % cell_filter_.size())) return nullptr;
    auto it = cells_.find(key);
    return it == cells_.end() ? nullptr : &triggers_[it->second];
}

int TriggerSet::door_state(int cx, int cy, int floor) const {
    const ScriptTrigger* t = cell_trigger(cx, cy, floor);
    if (!t) return -1;
    return t->open() ? 1 : 0;
}

size_t TriggerSet::box_count() const {
    size_t n = 0;
    for (const auto& kv : boxes_) n += kv.second.size();
    return n;
}

}  // namespace sacred::interact
