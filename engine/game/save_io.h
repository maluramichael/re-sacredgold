#pragma once
// Schreiber und Leser für Spielstände (game/savegame.h, interact/interact_save.h): little-endian, Gleitkommazahlen
// als rohe 4 oder 8 Byte, Zeichenketten mit u32-Länge. Der Leser prüft jeden Zugriff und jede Zahl von Einträgen
// gegen die Restbytes, damit ein beschädigter Puffer weder liest, was nicht da ist, noch Speicher in beliebiger
// Menge anfordert; jeder Fehler wirft std::runtime_error. Ohne Windows-Header.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"
#include "game/hero_inventory.h"
#include "gamedata/weapons.h"

namespace sacred::game {

class SaveWriter {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void boolean(bool v) { u8(v ? 1 : 0); }
    void u16(uint16_t v) { raw(v); }
    void i16(int16_t v) { raw(v); }
    void u32(uint32_t v) { raw(v); }
    void i32(int32_t v) { raw(v); }
    void u64(uint64_t v) { raw(v); }
    void i64(int64_t v) { raw(v); }
    void f32(float v) { raw(v); }
    void f64(double v) { raw(v); }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        buf_.insert(buf_.end(), s.begin(), s.end());
    }
    void bytes(const std::vector<uint8_t>& b) {
        u32(uint32_t(b.size()));
        buf_.insert(buf_.end(), b.begin(), b.end());
    }
    void append(const uint8_t* d, size_t n) { buf_.insert(buf_.end(), d, d + n); }
    // Zahl von Einträgen einer Liste.
    void count(size_t n) { u32(uint32_t(n)); }

    size_t size() const { return buf_.size(); }
    const std::vector<uint8_t>& data() const { return buf_; }
    std::vector<uint8_t> take() { return std::move(buf_); }

private:
    template <typename T>
    void raw(T v) {
        uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof(T));
        buf_.insert(buf_.end(), b, b + sizeof(T));
    }
    std::vector<uint8_t> buf_;
};

class SaveReader {
public:
    explicit SaveReader(ByteView v) : r_(v) {}

    uint8_t u8() {
        return guard([&] { return r_.u8(); });
    }
    bool boolean() {
        const uint8_t v = u8();
        if (v > 1) throw std::runtime_error("Ungültiger Wahrheitswert im Spielstand");
        return v != 0;
    }
    uint16_t u16() {
        return guard([&] { return r_.u16(); });
    }
    int16_t i16() {
        return guard([&] { return r_.read<int16_t>(); });
    }
    uint32_t u32() {
        return guard([&] { return r_.u32(); });
    }
    int32_t i32() {
        return guard([&] { return r_.i32(); });
    }
    uint64_t u64() {
        return guard([&] { return r_.read<uint64_t>(); });
    }
    int64_t i64() {
        return guard([&] { return r_.read<int64_t>(); });
    }
    float f32() {
        return guard([&] { return r_.read<float>(); });
    }
    double f64() {
        return guard([&] { return r_.read<double>(); });
    }
    std::string str() {
        const uint32_t n = u32();
        if (n > r_.remaining()) throw std::runtime_error("Zeichenkette über das Ende des Spielstands");
        return guard([&] { return r_.chars(n); });
    }
    std::vector<uint8_t> bytes() {
        const uint32_t n = u32();
        if (n > r_.remaining()) throw std::runtime_error("Bytefolge über das Ende des Spielstands");
        std::vector<uint8_t> out(n);
        for (uint32_t i = 0; i < n; ++i) out[i] = r_.u8();
        return out;
    }
    // Zahl der Einträge einer Liste; jeder Eintrag belegt mindestens min_bytes, sonst Fehler (keine Riesenlisten).
    size_t count(size_t min_bytes) {
        const uint32_t n = u32();
        if (min_bytes == 0) min_bytes = 1;
        if (size_t(n) > r_.remaining() / min_bytes)
            throw std::runtime_error("Listenlänge über das Ende des Spielstands");
        return n;
    }
    size_t remaining() const { return r_.remaining(); }
    size_t pos() const { return r_.pos(); }
    void expect_end() const {
        if (r_.remaining() != 0) throw std::runtime_error("Überzählige Bytes am Ende eines Abschnitts");
    }

private:
    template <typename F>
    auto guard(F f) -> decltype(f()) {
        try {
            return f();
        } catch (const std::out_of_range&) {
            throw std::runtime_error("Spielstand ist abgeschnitten");
        }
    }
    ByteReader r_;
};

// Wertesatz eines Gegenstands (ItemValues) Feld für Feld.
inline void write_values(SaveWriter& w, const ItemValues& v) {
    w.u32(v.type);
    w.u32(v.flags);
    w.u32(v.price);
    for (uint8_t x : v.sockets) w.u8(x);
    w.u8(v.required_level);
    for (uint8_t x : v.required) w.u8(x);
    w.u8(v.level);
    w.u8(v.skill);
    w.u8(v.skill_level);
    for (uint16_t x : v.damage_min) w.u16(x);
    for (uint16_t x : v.damage_max) w.u16(x);
    w.i16(v.attack);
    w.i16(v.defense);
    w.i16(v.value_30);
    for (int16_t x : v.resist) w.i16(x);
    for (uint16_t x : v.bonus_condition) w.u16(x);
    for (uint32_t x : v.bonus_effect) w.u32(x);
    for (int16_t x : v.bonus_value) w.i16(x);
    for (uint8_t x : v.legacy) w.u8(x);
    w.u8(v.smith_level);
}

// Bytes eines geschriebenen Wertesatzes (gleich ItemValues::kSize, die Felder liegen lückenlos).
constexpr size_t kValuesBytes = ItemValues::kSize;

inline ItemValues read_values(SaveReader& r) {
    ItemValues v;
    v.type = r.u32();
    v.flags = r.u32();
    v.price = r.u32();
    for (uint8_t& x : v.sockets) x = r.u8();
    v.required_level = r.u8();
    for (uint8_t& x : v.required) x = r.u8();
    v.level = r.u8();
    v.skill = r.u8();
    v.skill_level = r.u8();
    for (uint16_t& x : v.damage_min) x = r.u16();
    for (uint16_t& x : v.damage_max) x = r.u16();
    v.attack = r.i16();
    v.defense = r.i16();
    v.value_30 = r.i16();
    for (int16_t& x : v.resist) x = r.i16();
    for (uint16_t& x : v.bonus_condition) x = r.u16();
    for (uint32_t& x : v.bonus_effect) x = r.u32();
    for (int16_t& x : v.bonus_value) x = r.i16();
    for (uint8_t& x : v.legacy) x = r.u8();
    v.smith_level = r.u8();
    return v;
}

// Ein Gegenstand des Inventars (game/hero_inventory.h) Feld für Feld; auch in der Datei der gemeinsamen Truhe
// (game/shared_chest.h).
inline void write_item(SaveWriter& w, const InventoryItem& it) {
    w.u32(it.id);
    w.u32(it.type);
    w.i32(it.category);
    w.i32(it.weapon_kind);
    w.u8(it.size.width);
    w.u8(it.size.height);
    write_values(w, it.values);
    w.count(it.socketed.size());
    for (const ItemValues& v : it.socketed) write_values(w, v);
    w.u32(it.name_key);
}

// Kleinste Größe eines geschriebenen Gegenstands (ohne gesockelte).
constexpr size_t kItemMin = 4 + 4 + 4 + 4 + 1 + 1 + kValuesBytes + 4 + 4;

inline InventoryItem read_item(SaveReader& r) {
    InventoryItem it;
    it.id = r.u32();
    it.type = r.u32();
    it.category = r.i32();
    it.weapon_kind = r.i32();
    it.size.width = r.u8();
    it.size.height = r.u8();
    if (it.size.width < 1 || it.size.width > 8 || it.size.height < 1 || it.size.height > 8)
        throw std::runtime_error("Ungültige Größe eines Gegenstands");
    it.values = read_values(r);
    const size_t n = r.count(kValuesBytes);
    it.socketed.reserve(n);
    for (size_t i = 0; i < n; ++i) it.socketed.push_back(read_values(r));
    it.name_key = r.u32();
    return it;
}

// CRC-32 (IEEE 802.3, wie zlib) über einen Bereich.
inline uint32_t save_crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

}  // namespace sacred::game
