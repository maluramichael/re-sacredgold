#include "gamedata/text.h"

#include <algorithm>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"
#include "mods/mod_set.h"

namespace sacred {

uint32_t sacred_hash(const std::string& name) {
    int32_t h = 0;
    for (char ch : name) {
        int32_t c = static_cast<signed char>(ch);  // vorzeichenerweitert wie char auf x86
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        // Produkt und Summe laufen bewusst über (32 Bit), danach C-Rest mit Vorzeichen des Dividenden.
        const uint32_t wrapped = static_cast<uint32_t>(h) * 113u + static_cast<uint32_t>(c);
        const int32_t x = static_cast<int32_t>(wrapped);
        h = x % 999999991;
    }
    return static_cast<uint32_t>(h) & 0x7fffffffu;
}

uint32_t sacred_hash_number(uint32_t number) {
    return sacred_hash(std::to_string(number));
}

namespace {

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

}  // namespace

std::vector<uint8_t> utf8_to_utf16le(const std::string& text) {
    std::vector<uint8_t> out;
    out.reserve(text.size() * 2);
    auto put = [&out](uint32_t u) {
        out.push_back(uint8_t(u));
        out.push_back(uint8_t(u >> 8));
    };
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        const uint8_t c = uint8_t(text[i]);
        uint32_t cp = 0xFFFD;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
        }
        if (len > 1) {
            bool ok = i + len <= n;
            uint32_t v = len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
            for (size_t k = 1; ok && k < len; ++k) {
                const uint8_t d = uint8_t(text[i + k]);
                if ((d & 0xC0) != 0x80) ok = false;
                v = v << 6 | (d & 0x3F);
            }
            const uint32_t min = len == 2 ? 0x80 : len == 3 ? 0x800 : 0x10000;
            if (ok && v >= min && v <= 0x10FFFF && !(v >= 0xD800 && v <= 0xDFFF)) {
                cp = v;
            } else {
                cp = 0xFFFD;
                len = 1;
            }
        }
        if (cp >= 0x10000) {
            put(0xD800 + ((cp - 0x10000) >> 10));
            put(0xDC00 + ((cp - 0x10000) & 0x3FF));
        } else {
            put(cp);
        }
        i += len;
    }
    return out;
}

std::string utf16le_to_utf8(const uint8_t* data, size_t bytes, size_t* bad) {
    std::string out;
    out.reserve(bytes / 2);
    const size_t n = bytes / 2;
    size_t errors = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t u = uint32_t(data[2 * i]) | (uint32_t(data[2 * i + 1]) << 8);
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < n) {
            const uint32_t lo = uint32_t(data[2 * i + 2]) | (uint32_t(data[2 * i + 3]) << 8);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                append_utf8(out, 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00));
                ++i;
                continue;
            }
        }
        if (u >= 0xD800 && u <= 0xDFFF) {
            u = 0xFFFD;
            ++errors;
        }
        append_utf8(out, u);
    }
    if (bad) *bad = errors;
    return out;
}

TextTable::TextTable(std::vector<uint8_t> data) : data_(std::move(data)) {
    ByteView v(data_.data(), data_.size());
    const uint32_t n = v.read<uint32_t>(0);
    const uint64_t index_end = 4 + uint64_t(n) * 16;
    if (index_end > v.size) throw std::runtime_error("global.res: Verzeichnis länger als die Datei");
    entries_.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        const size_t o = 4 + size_t(i) * 16;
        TextEntry& e = entries_[i];
        e.id = v.read<uint32_t>(o);
        e.offset = v.read<uint32_t>(o + 4);
        e.flags = v.read<uint32_t>(o + 8);
        e.length = v.read<uint32_t>(o + 12);
        if (uint64_t(e.offset) + 4 + e.length > v.size || uint64_t(e.offset) + 4 < index_end)
            throw std::runtime_error("global.res: Text " + std::to_string(i) + " außerhalb des Textbereichs");
        if (i > 0 && entries_[i - 1].id >= e.id)
            throw std::runtime_error("global.res: Kennungen nicht aufsteigend bei Eintrag " + std::to_string(i));
    }
}

TextTable TextTable::load(const std::string& path) {
    TextTable t(read_file(path));
    // Mod-Texte für die Sprache des Ordners (scripts/us/global.res -> "us").
    const std::shared_ptr<const ModSet> mods = active_mods();
    if (mods->empty()) return t;
    const size_t cut = path.find_last_of("/\\");
    const std::string dir = cut == std::string::npos ? std::string() : path.substr(0, cut);
    const size_t cut2 = dir.find_last_of("/\\");
    const std::string language = cut2 == std::string::npos ? dir : dir.substr(cut2 + 1);
    const std::vector<ModText> texts = mods->texts(language);
    if (texts.empty()) return t;
    std::vector<std::pair<uint32_t, std::string>> list;
    for (const ModText& m : texts) list.emplace_back(key_id(m.key), m.text);
    const size_t added = t.set_texts(list);
    log_line("Mods: %zu Texte für \"%s\" gesetzt (%zu neu)", list.size(), language.c_str(), added);
    return t;
}

uint32_t TextTable::key_id(const std::string& key) {
    if (key.size() > 2 && key[0] == '0' && (key[1] == 'x' || key[1] == 'X')) {
        int64_t v = 0;
        if (parse_mod_int(key, &v)) return uint32_t(v);
    }
    return sacred_hash(key);
}

size_t TextTable::set_texts(const std::vector<std::pair<uint32_t, std::string>>& texts) {
    if (data_.size() < 4) data_.assign(4, 0);  // leere Tabelle: Platz für die Anzahl
    size_t added = 0;
    for (const auto& kv : texts) {
        const std::vector<uint8_t> u16 = utf8_to_utf16le(kv.second);
        // Text hinten anhängen; offset zählt ab Byte 4 der Datei, der Text liegt bei offset + 4.
        const uint32_t offset = uint32_t(data_.size() - 4);
        data_.insert(data_.end(), u16.begin(), u16.end());
        auto it = std::lower_bound(entries_.begin(), entries_.end(), kv.first,
                                   [](const TextEntry& e, uint32_t key) { return e.id < key; });
        if (it != entries_.end() && it->id == kv.first) {
            it->offset = offset;
            it->length = uint32_t(u16.size());
        } else {
            TextEntry e;
            e.id = kv.first;
            e.offset = offset;
            e.length = uint32_t(u16.size());
            entries_.insert(it, e);
            ++added;
        }
    }
    return added;
}

const TextEntry* TextTable::find(uint32_t id) const {
    auto it = std::lower_bound(entries_.begin(), entries_.end(), id,
                               [](const TextEntry& e, uint32_t key) { return e.id < key; });
    return it != entries_.end() && it->id == id ? &*it : nullptr;
}

ByteView TextTable::utf16(const TextEntry& e) const {
    return {data_.data() + e.offset + 4, e.length};
}

std::string TextTable::utf8(const TextEntry& e) const {
    ByteView b = utf16(e);
    return utf16le_to_utf8(b.data, b.size);
}

std::string TextTable::text(uint32_t id) const {
    const TextEntry* e = find(id);
    return e ? utf8(*e) : std::string();
}

}  // namespace sacred
