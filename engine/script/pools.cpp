// Poolbefehle (docs/module-script.md "Pools"): AddPoolPos (0x4790C0), GetPoolPos (0x4793D0), AddPoolRgn (0x47B480),
// GetPoolRgn (0x47B770), GetPoolPosition (0x47A0C0). Ein Pool ist eine Sammlung gleichnamiger Orte oder Flächen; ein
// Zug legt das Ergebnis als gewöhnliche DefPos ab und meldet in der Variable "PoolEmpty", ob nichts da war.
#include <algorithm>
#include <cstdlib>
#include <map>

#include "script/interpreter.h"

namespace sacred::script {
namespace {

constexpr int kPoolPos = 2, kPoolRgn = 3;

}  // namespace

Interpreter::DefPosEntry& Interpreter::pool_target(const std::string& name) {
    const std::string key = ascii_lower(name);
    auto it = defpos_index_.find(key);
    if (it == defpos_index_.end()) {
        it = defpos_index_.emplace(key, defpos_.size()).first;
        defpos_.emplace_back();
    }
    DefPosEntry& e = defpos_[it->second];
    e = DefPosEntry();
    e.name = name;
    e.count = 2;
    return e;
}

bool Interpreter::op_pool(const Record& r) {
    // ConstructVar (0x460720) streicht auch jedes '+', dem kein "VAR(" folgt ("POOL_RG+VAR(x)+_ESKORTE").
    const auto text = [this](const std::string& s) {
        std::string t = expand(s);
        t.erase(std::remove(t.begin(), t.end(), '+'), t.end());
        return t;
    };
    std::vector<std::string> names;
    std::vector<int32_t> numbers;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x01) names.push_back(text(o.s));
        if (o.tag == 0x0B) numbers.push_back(number(o));
    }
    const auto named = [this](int kind, const std::string& name) {
        std::vector<size_t> found;
        for (size_t i = 0; i < pools_.size(); ++i)
            if (pools_[i].kind == kind && iequals(pools_[i].name, name)) found.push_back(i);
        return found;
    };
    // Ein Wurf nur bei mehr als einem (0x479B89).
    const auto draw = [this](size_t n) { return n > 1 ? size_t(host_.random()) % n : size_t(0); };
    // Ziel (x, y) und, wenn vorhanden, Radius und Ebene aus den Zahlen eines Poolorts.
    const auto place = [](DefPosEntry& e, const int32_t* v, int n) {
        e.count = 0;
        while (e.count < n && (e.count < 2 || v[e.count] != -1)) {
            e.v[e.count] = v[e.count];
            ++e.count;
        }
    };

    if (r.op == 108 || r.op == 112) {
        // Name (der letzte) und Zahlen; ohne die ersten zwei (Ort) oder sechs (Fläche) entsteht nichts.
        const size_t need = r.op == 108 ? 2 : 6;
        if (names.empty() || names.back().empty() || numbers.size() < need) return false;
        PoolEntry e;
        e.kind = r.op == 108 ? kPoolPos : kPoolRgn;
        e.name = names.back();
        const size_t most = r.op == 108 ? 4 : 8;
        for (size_t i = 0; i < numbers.size() && i < most; ++i) e.v[i] = numbers[i];
        for (size_t i = 0; i < need; ++i)
            if (e.v[i] == -1) return false;
        pools_.push_back(std::move(e));
        return true;
    }

    if (r.op == 109 || r.op == 113) {
        if (names.empty() || names[0].empty()) return false;
        const int kind = r.op == 109 ? kPoolPos : kPoolRgn;
        std::vector<size_t> found = named(kind, names[0]);
        if (names.size() < 2 || names[1].empty()) {  // nur der Name: der Pool wird geleert
            for (size_t i = found.size(); i-- > 0;) pools_.erase(pools_.begin() + std::ptrdiff_t(found[i]));
            return true;
        }
        if (r.op == 109) {
            if (iequals(names[1], "PoolEmpty")) {  // 0x479839: nur die Variable, immer 0
                set_var("PoolEmpty", 0);
                return true;
            }
            DefPosEntry& e = pool_target(names[1]);
            if (!found.empty()) {
                const size_t i = found[draw(found.size())];
                place(e, pools_[i].v, 4);
                pools_.erase(pools_.begin() + std::ptrdiff_t(i));
            }
        } else {
            // Eine Fläche füllt bis zu drei Ziele: erste Ecke, zweite Ecke, Punkt (mit Radius, wenn gegeben).
            const size_t targets = (std::min)(names.size() - 1, size_t(3));
            for (size_t k = 0; k < targets; ++k) pool_target(names[k + 1]);
            if (!found.empty()) {
                const size_t i = found[draw(found.size())];
                for (size_t k = 0; k < targets; ++k) {
                    DefPosEntry& e = defpos_[defpos_index_[ascii_lower(names[k + 1])]];
                    place(e, pools_[i].v + 2 * k, k == 2 ? 3 : 2);
                }
                pools_.erase(pools_.begin() + std::ptrdiff_t(i));
            }
        }
        set_var("PoolEmpty", found.empty() ? 1 : 0);
        return true;
    }

    // 133 GetPoolPosition: die Pools "<Name><Richtung>". Mit 04 (kleinste, größte Richtung) würfelt jedes 92 eine noch
    // nicht gezogene Richtung und schreibt sie in seine Variable; ohne 04 nennt die Variable die Richtung. Jedes 92
    // legt einen Ort dieser Richtung unter seinem zweiten Namen ab. Die Pools selbst bleiben (0x47A743).
    if (names.empty() || names[0].empty()) return false;
    const std::string& prefix = names[0];
    std::map<int, std::vector<size_t>> by_direction;
    size_t left = 0;
    for (size_t i = 0; i < pools_.size(); ++i) {
        const PoolEntry& e = pools_[i];
        if (e.kind != kPoolPos || e.name.size() < prefix.size() || e.name.find(prefix) == std::string::npos) continue;
        by_direction[std::atoi(e.name.c_str() + prefix.size())].push_back(i);
        ++left;
    }
    const Operand* range = r.find(0x04);
    std::vector<int> unused;
    if (range && !range->named)
        for (int d = range->v[0]; range->v[0] > 0 && d <= range->v[1]; ++d)
            if (by_direction.count(d)) unused.push_back(d);
    bool empty = false, any = false;
    for (const Operand& o : r.operands) {
        if (o.tag != 0x92) continue;
        const std::string var = text(o.s), target = text(o.s2);
        any = true;
        int direction = 0;
        if (range) {
            if (unused.empty())  // alle gezogen: die Richtungen, in denen noch ein Ort liegt (0x47A666)
                for (int d = range->v[0]; d <= range->v[1] && d - range->v[0] < 16; ++d)
                    if (!by_direction[d].empty()) unused.push_back(d);
            if (!unused.empty()) {
                const size_t i = draw(unused.size());
                direction = unused[i];
                unused.erase(unused.begin() + std::ptrdiff_t(i));
            }
        } else {
            get_var(var, direction);
        }
        std::vector<size_t>& bucket = by_direction[direction];
        if (!left || bucket.empty()) {
            empty = true;  // Original: ohne Orte dieser Richtung würfelte es endlos; hier "leer" (eigene Festlegung)
            continue;
        }
        const size_t i = draw(bucket.size());
        place(pool_target(target), pools_[bucket[i]].v, 4);
        bucket.erase(bucket.begin() + std::ptrdiff_t(i));
        --left;
        if (range) set_var(var, direction);
    }
    set_var("PoolEmpty", empty ? 1 : 0);
    return any;
}

}  // namespace sacred::script
