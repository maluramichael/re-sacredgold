#include "script/vectoren.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace sacred::script {

std::string ascii_lower(const std::string& s) {
    std::string r = s;
    for (char& c : r)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return r;
}

bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

bool istarts_with(const std::string& s, const char* prefix) {
    const size_t n = std::strlen(prefix);
    return s.size() >= n && iequals(s.substr(0, n), std::string(prefix));
}

void Vectoren::build_index() const {
    if (!index_.empty() || functions.empty()) return;
    index_.reserve(functions.size());
    for (size_t i = 0; i < functions.size(); ++i) index_.emplace_back(ascii_lower(functions[i].name), int(i));
    // stabil sortieren: bei gleichen Namen gewinnt der erste Eintrag (wie die lineare Suche 0x460590)
    std::stable_sort(index_.begin(), index_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
}

int Vectoren::find_function(const std::string& name) const {
    build_index();
    const std::string key = ascii_lower(name);
    auto it = std::lower_bound(index_.begin(), index_.end(), key,
                               [](const std::pair<std::string, int>& e, const std::string& k) { return e.first < k; });
    if (it == index_.end() || it->first != key) return -1;
    return it->second;
}

int Vectoren::find_quest(uint32_t id) const {
    for (size_t i = 1; i < quests.size(); ++i)
        if (quests[i].id == id) return int(i);
    return -1;
}

namespace {
// Reads the count of a table whose entries take at least this many bytes and refuses one the file cannot hold.
uint32_t read_count(ByteReader& r, size_t entry_least, const char* table) {
    const uint32_t count = r.u32();
    if (uint64_t(count) * entry_least > r.remaining())
        throw std::runtime_error(std::string("Vectoren.bin: ") + table + " zu lang");
    return count;
}

void read_list(ByteReader& r, std::vector<uint32_t>& out) {
    out.resize(read_count(r, 4, "Regionsliste"));
    for (uint32_t& x : out) x = r.u32();
}
}  // namespace

Vectoren parse_vectoren(ByteView data) {
    Vectoren v;
    ByteReader r(data);
    // (1) Funktionsblöcke, 84 Byte
    v.functions.resize(read_count(r, 84, "Funktionstabelle"));
    for (FunctionBlock& f : v.functions) {
        f.name = data.read_string(r.pos(), 64);
        r.skip(64);
        f.offset = r.i32();
        f.length = r.i32();
        f.quest = r.i32();
        f.region = r.i32();
        f.reserved = r.i32();
    }
    // (2) Quests, 292 Byte
    v.quests.resize(read_count(r, 292, "Questtabelle"));
    for (QuestEntry& q : v.quests) {
        q.id = r.u32();
        q.name = data.read_string(r.pos(), 64);
        r.skip(64);
        const ByteView zero = data.sub(r.pos(), 192);
        q.zero_ok = std::all_of(zero.begin(), zero.end(), [](uint8_t b) { return b == 0; });
        r.skip(192);
        for (int32_t& x : q.values) x = r.i32();
    }
    // (3) Regionen, variabel lang
    // Fixed part of a region: id, name[64], five values, the counts of its three lists and of its parts.
    constexpr size_t kRegionLeast = 4 + 64 + 5 * 4 + 3 * 4 + 4;
    v.regions.resize(read_count(r, kRegionLeast, "Regionstabelle"));
    for (RegionEntry& g : v.regions) {
        g.id = r.u32();
        g.name = data.read_string(r.pos(), 64);
        r.skip(64);
        for (int32_t& x : g.values) x = r.i32();
        for (auto& l : g.lists) read_list(r, l);
        g.subs.resize(read_count(r, 32, "Regionseinträge"));
        for (RegionEntry::Sub& s : g.subs) {
            read_list(r, s.list);
            for (int32_t& x : s.values) x = r.i32();
            for (uint8_t& b : s.tail) b = r.u8();
        }
    }
    v.rest = r.remaining();
    return v;
}

}  // namespace sacred::script
