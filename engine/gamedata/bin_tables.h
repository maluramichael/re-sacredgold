#pragma once
// Tabellen unter bin/ (vom eingebauten Compiler der Exe aus nicht mitgelieferten Texten übersetzt).
// Formatwissen: OpenSacred docs/02-data-formats.md §6.3 (jede Datei bis zum letzten Byte), openheilig
// formats/balance-bin.md ("Counted tail and HorseData"), Aytackydln docs/game-file-formats.md
// ("SacredSetEntryLayout", "SacredStairsCellLayout"). Jeder Leser prüft, dass er die Datei genau bis zum
// Ende verbraucht (belegt am Datensatz GOG 2.28 durch tests/test_gamedata.cpp).
// Nicht hier: der NetScript-Bytecode (bin/**/FunkCode.bin, StartCode.bin, QuestCode.bin ...).
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// ---------------------------------------------------------------------------------------------------------
// Balance.bin: u32 Länge (4.896), dann ein Abbild der Balance-Variablen des Clients (Wörter, f32 oder i32 je
// Schlüssel), dann sieben gezählte Tabellen. Schlüsselnamen und Offsets nach OpenSacred §6.3.
struct BalanceItemRow {
    int32_t a = 0, b = 0, c = 0;  // erste Zeile (-1, -1, n): n höchste Sockelzahl der Familie
};
struct BalanceItemList {
    uint32_t key = 0;  // Familie 0..32 (unteres Byte von Vorlagenwort 38)
    std::vector<BalanceItemRow> rows;
};
struct BalancePair {
    uint32_t key = 0;
    uint32_t value = 0;
};
struct BalanceHorse {
    int32_t key = 0;         // Pferdeklasse 1..9
    int32_t values[7] = {};  // Tempo, Trampel-Grundwerte, Lebenskurve, Regeneration, nötige Reitfertigkeit
};
struct BalanceEffectChance {
    uint32_t effect = 0;
    float a = 0, b = 0, c = 0;  // Chance (1 - a/(b + v)) * 100 + 0,5 Prozent, höchstens c
};
struct BalanceKeyList {
    uint32_t key = 0;  // Waffenfertigkeit
    std::vector<uint32_t> items;
};
struct BalanceRegion {
    static constexpr size_t kSize = 64;
    uint8_t areas[16] = {};  // Gebietsnummern, 0 unbenutzt
    std::string name_key;    // Textschlüssel (Name, wird gehasht), leer bei unbenutzten Sätzen
    uint32_t kills = 0;      // Summe der Tötungen
    uint32_t warning = 0;
    uint32_t remaining = 0;
    uint8_t index = 0;
};

struct BalanceTable {
    static constexpr uint32_t kImageSize = 4896;

    std::vector<uint8_t> image;                       // Abbild ab Dateibyte 4, Offsets unten relativ dazu
    std::vector<BalanceItemList> item_lists;          // Tabelle 1 (33)
    std::vector<BalancePair> quality_weights;         // Tabelle 2 (18)
    std::vector<BalancePair> quality_passes;          // Tabelle 3 (16)
    std::vector<BalanceHorse> horses;                 // Tabelle 4 (9), HorseData
    std::vector<BalanceEffectChance> effect_chances;  // Tabelle 5 (5)
    std::vector<BalanceKeyList> weapon_skill_items;   // Tabelle 6 (6)
    std::vector<BalanceRegion> regions;               // Tabelle 7 (32)

    float f32(uint32_t offset) const;
    int32_t i32(uint32_t offset) const;
    uint32_t u32(uint32_t offset) const { return static_cast<uint32_t>(i32(offset)); }

    // Benannte Werte (Offsets im Abbild nach OpenSacred §6.3, Werte am Datensatz belegt).
    static constexpr uint32_t kBalanceDmg = 0x000;     // f32
    static constexpr uint32_t kSkillLearn2 = 0x30C;    // i32
    static constexpr uint32_t kGameSpeed = 0x6FC;      // f32
    static constexpr uint32_t kWaffenAll = 0x7AC;      // f32[5] nach Stufenbändern
    static constexpr uint32_t kFernAll = 0x7C0;        // f32[5]
    static constexpr uint32_t kRuestAll = 0x7D4;       // f32[5]
    static constexpr uint32_t kMagieAll = 0x7E8;       // f32[5]
    static constexpr uint32_t kAllOverLv = 0x7FC;      // i32[5] Beginn der Stufenbänder
    static constexpr uint32_t kDropSonst = 0x8A8;      // i32
    static constexpr uint32_t kGoldProLevelA = 0x8AC;  // i32
    static constexpr uint32_t kGoldProLevelB = 0x8B0;  // i32
    static constexpr uint32_t kHealthbar = 0x8D8;      // ARGB
    static constexpr uint32_t kHealthborder = 0x8DC;   // ARGB
    static constexpr uint32_t kArgbInfoText = 0x95C;   // ARGB
    static constexpr uint32_t kTransSize = 0x960;      // f32
    static constexpr uint32_t kTransValu = 0x964;      // f32
    static constexpr uint32_t kEffectRecords = 0x9DC;  // 74 x f32[6] bis 0x10CC
    static constexpr uint32_t kEffectRecordCount = 74;
    static constexpr uint32_t kDaemonDamageBonus = 0x131C;  // f32, letzte Variable

    static BalanceTable parse(ByteView file);
};

// ---------------------------------------------------------------------------------------------------------
// World.bin: u32 n (3.855), n x i32[3]; erste Zeile (-1, -1, -1), meist (i, 3392 + 64 (i - 1), 0).
// Bedeutung vermutet (OpenSacred: Tabelle Kennung -> Offset von 64-Byte-Blöcken).
struct WorldBinRow {
    int32_t v[3] = {};
};
struct WorldBin {
    std::vector<WorldBinRow> rows;
    static WorldBin parse(ByteView file);
};

// World2.bin: u32 32.768, dann 32.768 Byte (vermutet: Karte 256 x 128).
struct World2Bin {
    std::vector<uint8_t> bytes;
    static World2Bin parse(ByteView file);
};

// sets.bin: u32 66, 66 x 112 Byte. Satz 0 ganz 0xCC (unbenutzt). Sonst u32 items[10], u32 Schlüssel des
// Namens (Bit 31 gesetzt, untere 31 Bit = global.res-Kennung), u8 Teilezahl, u8 Setnummer (= Platz),
// 2 Byte, 64 Byte 0 (OpenSacred §6.3, Aytackydln). Die Setboni stehen nicht in der Datei.
struct ItemSet {
    static constexpr size_t kSize = 112;
    uint32_t items[10] = {};
    uint32_t name_key = 0;
    uint8_t piece_count = 0;
    uint8_t number = 0;
    uint8_t bytes_2e[2] = {};
    bool used = false;  // nicht der 0xCC-Satz

    uint32_t text_id() const { return name_key & 0x7fffffffu; }
};
struct SetsBin {
    std::vector<ItemSet> sets;
    static SetsBin parse(ByteView file);
};

// wpmod.bin: u32 572, je Vorlage u32 words[53], u32 k, k x u32[6] (magische Boni). Wortbedeutungen nach
// OpenSacred docs/re/items.md "The template".
struct WeaponModBonus {
    uint32_t v[6] = {};
};
struct WeaponModTemplate {
    uint32_t words[53] =
        {};  // 0-4 Typen, 6 Schadensskala, 7 Streuung, 38 Familie/Flags, 39 Mindeststufe, 40 Drop-Qualität
    std::vector<WeaponModBonus> bonuses;
};
struct WpmodBin {
    std::vector<WeaponModTemplate> templates;
    static WpmodBin parse(ByteView file);
};

// wea.bin: Listen {u32 k; u32 ids[k]} bis Dateiende (256 Listen): Waffenpools (OpenSacred §6.3).
struct WeaBin {
    std::vector<std::vector<uint32_t>> lists;
    static WeaBin parse(ByteView file);
};

// treppe.bin: Paare (u32 Zelle, u32 Zielzelle) bis Dateiende, Schlüssel streng aufsteigend; Zelle gepackt als
// Stockwerk << 26 | y << 13 | x (OpenSacred §6.3).
struct StairCell {
    uint32_t packed = 0;
    uint32_t floor() const { return packed >> 26; }
    uint32_t y() const { return (packed >> 13) & 0x1FFF; }
    uint32_t x() const { return packed & 0x1FFF; }
};
struct StairPair {
    StairCell from, to;
};
struct TreppeBin {
    std::vector<StairPair> pairs;
    static TreppeBin parse(ByteView file);
};

// static10_18.bin: "map\0", u32 n (2.574), Nullen bis 0x100, n x u32[4] (zwei Paare alt/neu, das zweite
// 0xCCCCCCCC zweimal, wenn unbenutzt). Umnummerierung der Statics von 1.0 nach 1.8 (OpenSacred §6.3).
struct StaticRemapRow {
    uint32_t v[4] = {};
    bool second_unset() const { return v[2] == 0xCCCCCCCCu && v[3] == 0xCCCCCCCCu; }
};
struct StaticRemapBin {
    std::vector<StaticRemapRow> rows;
    static StaticRemapBin parse(ByteView file);
};

// merc.bin, Addon/merc.bin (117 x), MultiStart.bin (48 x): Sätze (u32 0, i32 x, i32 y, u32 Art).
// merc: Art 0 Händler, 1 Schmied, 2 Kampfmeister, 3 Pferdehändler (OpenSacred §6.3).
struct MapPoint {
    uint32_t zero = 0;
    int32_t x = 0, y = 0;
    uint32_t kind = 0;
};
struct PointsBin {
    std::vector<MapPoint> points;
    static PointsBin parse(ByteView file);
};

// Rust.bin: u32 85, je Eintrag u32 k und k x (u32, u32): Rüstungswechsel je Kreaturtyp (0x43CA20, game/fill_packs.h).
struct RustEntry {
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
};
struct RustBin {
    std::vector<RustEntry> entries;
    static RustBin parse(ByteView file);
};

}  // namespace sacred
