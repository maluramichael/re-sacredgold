#include "gamedata/gamedata.h"

#include <cstdio>

#include "assets/vfs.h"
#include "core/file.h"
#include "gamedata/table_fields.h"

namespace sacred {

namespace {

std::vector<uint8_t> read_rel(const Vfs& vfs, const std::string& rel) {
    return read_file(vfs.require(rel));
}

template <typename T>
T parse_rel(const Vfs& vfs, const std::string& rel) {
    std::vector<uint8_t> d = read_rel(vfs, rel);
    return T::parse({d.data(), d.size()});
}

std::string two_digits(int n) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d", n);
    return buf;
}

}  // namespace

uint32_t texture_archive_count(const Vfs& vfs, const std::string& rel) {
    const std::string p = vfs.find(rel);
    if (p.empty()) return 0;
    RandomAccessFile f(p);
    if (f.size() < 8) return 0;
    uint32_t n = 0;
    f.read_at(4, &n, 4);
    return n;
}

uint32_t item_overlay_texture_offset(const Vfs& vfs, int n) {
    uint32_t sum = texture_archive_count(vfs, "PAK/texture.pak");
    for (int k = 0; k < n; ++k) sum += texture_archive_count(vfs, "PAK/texture" + two_digits(k) + ".pak");
    return sum;
}

GameData GameData::load(const Vfs& vfs, const std::string& language) {
    GameData g;
    // Die deutsche Retail-Fassung legt ihre Texte unter scripts/de/ ab, die GOG-Fassung nur unter scripts/us/.
    const bool german =
        vfs.find("scripts/" + language + "/global.res").empty() && !vfs.find("scripts/de/global.res").empty();
    g.texts = TextTable::load(vfs.require("scripts/" + (german ? std::string("de") : language) + "/global.res"));
    g.items = ItemTable::load(vfs.require("PAK/Items.pak"));
    for (int n = 0; n < 16; ++n) {
        const std::string rel = "PAK/Items" + two_digits(n) + ".pak";
        const std::string p = vfs.find(rel);
        if (!p.empty()) g.item_overlays += g.items.apply_overlay(p, item_overlay_texture_offset(vfs, n));
    }
    g.weapons = WeaponTable::load(vfs.require("PAK/Weapon.pak"));
    g.inheritance = apply_weapon_inheritance(g.items, g.weapons);
    // tables/Items.csv der aktiven Mods nach Überlagerung und Vererbung, damit die Zeilen des Mods das letzte
    // Wort haben (table_fields.h).
    apply_mod_rows_items(g.items);
    g.creatures = CreatureTable::load(vfs.require("PAK/Creature.pak"));
    g.motions = MotionTable::load(vfs.require("PAK/MOTIONS.PAK"));
    g.sound_profiles = SoundProfileTable::load(vfs.require("PAK/sndProfiles.pak"));
    g.triggers = TriggerTable::load(vfs.require("World/Triggers.PAK"));
    g.balance = parse_rel<BalanceTable>(vfs, "bin/Balance.bin");
    g.world = parse_rel<WorldBin>(vfs, "bin/World.bin");
    g.world2 = parse_rel<World2Bin>(vfs, "bin/World2.bin");
    g.sets = parse_rel<SetsBin>(vfs, "bin/sets.bin");
    g.wpmod = parse_rel<WpmodBin>(vfs, "bin/wpmod.bin");
    g.wea = parse_rel<WeaBin>(vfs, "bin/wea.bin");
    g.treppe = parse_rel<TreppeBin>(vfs, "bin/treppe.bin");
    g.static_remap = parse_rel<StaticRemapBin>(vfs, "bin/static10_18.bin");
    g.merc = parse_rel<PointsBin>(vfs, "bin/merc.bin");
    g.merc_addon = parse_rel<PointsBin>(vfs, "bin/Addon/merc.bin");
    g.multi_start = parse_rel<PointsBin>(vfs, "bin/MultiStart.bin");
    g.rust = parse_rel<RustBin>(vfs, "bin/Rust.bin");
    for (int n = 0; n < 100; ++n) {
        const std::string p = vfs.find("Templates/Hero" + two_digits(n) + ".ptx");
        if (p.empty()) break;
        g.heroes.push_back(HeroTemplate::load(p));
    }
    return g;
}

}  // namespace sacred
