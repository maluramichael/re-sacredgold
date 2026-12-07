#include "gamedata/bin_tables.h"

#include <stdexcept>

namespace sacred {

namespace {

void expect_end(const ByteReader& r, const char* what) {
    if (r.remaining() != 0)
        throw std::runtime_error(std::string(what) + ": " + std::to_string(r.remaining()) + " Bytes übrig");
}

// Zahl, die als Anzahl gelesen wird, gegen den Rest der Datei begrenzen (min_bytes je Eintrag).
uint32_t checked_count(ByteReader& r, size_t min_bytes, const char* what) {
    const uint32_t n = r.u32();
    if (min_bytes && uint64_t(n) * min_bytes > r.remaining())
        throw std::runtime_error(std::string(what) + ": Anzahl " + std::to_string(n) + " passt nicht in die Datei");
    return n;
}

}  // namespace

// ----- Balance.bin --------------------------------------------------------------------------------------

float BalanceTable::f32(uint32_t offset) const {
    return ByteView(image.data(), image.size()).read<float>(offset);
}
int32_t BalanceTable::i32(uint32_t offset) const {
    return ByteView(image.data(), image.size()).read<int32_t>(offset);
}

BalanceTable BalanceTable::parse(ByteView file) {
    ByteReader r(file);
    BalanceTable t;
    const uint32_t len = checked_count(r, 1, "Balance.bin");
    t.image.assign(file.data + 4, file.data + 4 + len);
    r.skip(len);

    // Tabelle 1: {key, m, m x 12 Byte}
    uint32_t n = checked_count(r, 8, "Balance.bin Tabelle 1");
    for (uint32_t i = 0; i < n; ++i) {
        BalanceItemList l;
        l.key = r.u32();
        const uint32_t m = checked_count(r, 12, "Balance.bin Tabelle 1");
        for (uint32_t k = 0; k < m; ++k) {
            BalanceItemRow row;
            row.a = r.i32();
            row.b = r.i32();
            row.c = r.i32();
            l.rows.push_back(row);
        }
        t.item_lists.push_back(std::move(l));
    }
    // Tabellen 2 und 3: Paare
    for (std::vector<BalancePair>* dst : {&t.quality_weights, &t.quality_passes}) {
        n = checked_count(r, 8, "Balance.bin Paare");
        for (uint32_t i = 0; i < n; ++i) {
            BalancePair p;
            p.key = r.u32();
            p.value = r.u32();
            dst->push_back(p);
        }
    }
    // Tabelle 4: HorseData {i32 key, i32[7]}
    n = checked_count(r, 32, "Balance.bin HorseData");
    for (uint32_t i = 0; i < n; ++i) {
        BalanceHorse h;
        h.key = r.i32();
        for (int32_t& v : h.values) v = r.i32();
        t.horses.push_back(h);
    }
    // Tabelle 5: {u32 Effekt, f32 a, b, c}
    n = checked_count(r, 16, "Balance.bin Effektchancen");
    for (uint32_t i = 0; i < n; ++i) {
        BalanceEffectChance e;
        e.effect = r.u32();
        e.a = r.read<float>();
        e.b = r.read<float>();
        e.c = r.read<float>();
        t.effect_chances.push_back(e);
    }
    // Tabelle 6: {key, m, m x u32}
    n = checked_count(r, 8, "Balance.bin Waffenfertigkeiten");
    for (uint32_t i = 0; i < n; ++i) {
        BalanceKeyList l;
        l.key = r.u32();
        const uint32_t m = checked_count(r, 4, "Balance.bin Waffenfertigkeiten");
        for (uint32_t k = 0; k < m; ++k) l.items.push_back(r.u32());
        t.weapon_skill_items.push_back(std::move(l));
    }
    // Tabelle 7: Regionen zu 64 Byte
    n = checked_count(r, BalanceRegion::kSize, "Balance.bin Regionen");
    for (uint32_t i = 0; i < n; ++i) {
        BalanceRegion g;
        for (uint8_t& a : g.areas) a = r.u8();
        const std::string key = r.chars(32);
        g.name_key = key.substr(0, key.find('\0'));
        g.kills = r.u32();
        g.warning = r.u32();
        g.remaining = r.u32();
        g.index = r.u8();
        r.skip(3);
        t.regions.push_back(g);
    }
    expect_end(r, "Balance.bin");
    return t;
}

// ----- World.bin, World2.bin ----------------------------------------------------------------------------

WorldBin WorldBin::parse(ByteView file) {
    ByteReader r(file);
    WorldBin w;
    const uint32_t n = checked_count(r, 12, "World.bin");
    w.rows.resize(n);
    for (WorldBinRow& row : w.rows)
        for (int32_t& v : row.v) v = r.i32();
    expect_end(r, "World.bin");
    return w;
}

World2Bin World2Bin::parse(ByteView file) {
    ByteReader r(file);
    World2Bin w;
    const uint32_t n = checked_count(r, 1, "World2.bin");
    w.bytes.assign(file.data + 4, file.data + 4 + n);
    r.skip(n);
    expect_end(r, "World2.bin");
    return w;
}

// ----- sets.bin -----------------------------------------------------------------------------------------

SetsBin SetsBin::parse(ByteView file) {
    ByteReader r(file);
    SetsBin s;
    const uint32_t n = checked_count(r, ItemSet::kSize, "sets.bin");
    for (uint32_t i = 0; i < n; ++i) {
        ByteView rec = file.sub(r.pos(), ItemSet::kSize);
        r.skip(ItemSet::kSize);
        ItemSet set;
        for (int k = 0; k < 10; ++k) set.items[k] = rec.read<uint32_t>(4 * size_t(k));
        set.name_key = rec.read<uint32_t>(40);
        set.piece_count = rec.read<uint8_t>(44);
        set.number = rec.read<uint8_t>(45);
        set.bytes_2e[0] = rec.read<uint8_t>(46);
        set.bytes_2e[1] = rec.read<uint8_t>(47);
        set.used = set.name_key != 0xCCCCCCCCu;
        s.sets.push_back(set);
    }
    expect_end(r, "sets.bin");
    return s;
}

// ----- wpmod.bin ----------------------------------------------------------------------------------------

WpmodBin WpmodBin::parse(ByteView file) {
    ByteReader r(file);
    WpmodBin w;
    const uint32_t n = checked_count(r, 54 * 4, "wpmod.bin");
    for (uint32_t i = 0; i < n; ++i) {
        WeaponModTemplate t;
        for (uint32_t& v : t.words) v = r.u32();
        const uint32_t k = checked_count(r, 24, "wpmod.bin Boni");
        t.bonuses.resize(k);
        for (WeaponModBonus& b : t.bonuses)
            for (uint32_t& v : b.v) v = r.u32();
        w.templates.push_back(std::move(t));
    }
    expect_end(r, "wpmod.bin");
    return w;
}

// ----- wea.bin ------------------------------------------------------------------------------------------

WeaBin WeaBin::parse(ByteView file) {
    ByteReader r(file);
    WeaBin w;
    while (r.remaining() > 0) {
        const uint32_t k = checked_count(r, 4, "wea.bin");
        std::vector<uint32_t> list(k);
        for (uint32_t& v : list) v = r.u32();
        w.lists.push_back(std::move(list));
    }
    return w;
}

// ----- treppe.bin ---------------------------------------------------------------------------------------

TreppeBin TreppeBin::parse(ByteView file) {
    if (file.size % 8) throw std::runtime_error("treppe.bin: Größe kein Vielfaches von 8");
    ByteReader r(file);
    TreppeBin t;
    t.pairs.resize(file.size / 8);
    for (StairPair& p : t.pairs) {
        p.from.packed = r.u32();
        p.to.packed = r.u32();
    }
    return t;
}

// ----- static10_18.bin ----------------------------------------------------------------------------------

StaticRemapBin StaticRemapBin::parse(ByteView file) {
    if (file.size < 0x100 || std::string(reinterpret_cast<const char*>(file.data), 4) != std::string("map\0", 4))
        throw std::runtime_error("static10_18.bin: Kennung map fehlt");
    const uint32_t n = file.read<uint32_t>(4);
    if (0x100 + uint64_t(n) * 16 != file.size) throw std::runtime_error("static10_18.bin: Größe passt nicht");
    StaticRemapBin s;
    s.rows.resize(n);
    for (uint32_t i = 0; i < n; ++i)
        for (int k = 0; k < 4; ++k) s.rows[i].v[k] = file.read<uint32_t>(0x100 + 16 * size_t(i) + 4 * size_t(k));
    return s;
}

// ----- merc.bin, MultiStart.bin -------------------------------------------------------------------------

PointsBin PointsBin::parse(ByteView file) {
    if (file.size % 16) throw std::runtime_error("Punkttabelle: Größe kein Vielfaches von 16");
    ByteReader r(file);
    PointsBin p;
    p.points.resize(file.size / 16);
    for (MapPoint& m : p.points) {
        m.zero = r.u32();
        m.x = r.i32();
        m.y = r.i32();
        m.kind = r.u32();
    }
    return p;
}

// ----- Rust.bin -----------------------------------------------------------------------------------------

RustBin RustBin::parse(ByteView file) {
    ByteReader r(file);
    RustBin b;
    const uint32_t n = checked_count(r, 4, "Rust.bin");
    for (uint32_t i = 0; i < n; ++i) {
        RustEntry e;
        const uint32_t k = checked_count(r, 8, "Rust.bin Paare");
        for (uint32_t j = 0; j < k; ++j) {
            const uint32_t a = r.u32();
            const uint32_t c = r.u32();
            e.pairs.emplace_back(a, c);
        }
        b.entries.push_back(std::move(e));
    }
    expect_end(r, "Rust.bin");
    return b;
}

}  // namespace sacred
