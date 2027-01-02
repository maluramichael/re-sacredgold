#pragma once
// Benannte Werte aus Balance.bin für die Regeln. Offsets relativ zum Abbild (BalanceTable::image, also Dateibyte
// minus 4). Namen und Dateioffsets nach openheilig formats/generated/balance-keymap.tsv (MIT, dort aus dem
// Schlüsselparser der Exe), umgerechnet; die Werte prüft tests/test_rules.cpp am Datensatz der GOG 2.28
// (rules_balance). Bedeutungen nach OpenSacred docs/re/fight.md und items.md (dort mit Adressen der Exe).
//
// Zeilen nach Schwierigkeit: eine Sechserzeile hält [Silber, Gold, Platin, Niob, global, Bronze]; Bronze nimmt
// den sechsten Wert, sonst Index d - 1 (OpenSacred fight.md "What the difficulty changes", 0x553D70; openheilig
// balance-bin.md "The layout"). Die Stufenbänder (WaffenAll ...) sind Fünferzeilen nach Stufe, nicht nach
// Schwierigkeit.
#include <cstdint>

#include "gamedata/bin_tables.h"
#include "rules/types.h"

namespace sacred::rules {

namespace bal {
// Grundfaktoren
constexpr uint32_t BalanceDmg = 0x000, BalanceRes = 0x004, BalanceMag = 0x008;
constexpr uint32_t BalanceResPh = 0x00C;  // f32[4] Ph, Fe, Ma, Gi: 22, 17, 17, 25
constexpr uint32_t BalStatOff = 0x01C;    // 20
constexpr uint32_t BalCharD = 0x020;      // f32[4] PD, FD, MD, GD: 220, 440, 220, 440
constexpr uint32_t BalCharR = 0x030;      // f32[4] PR, FR, MR, GR: 280, 280, 320, 260
// Fertigkeitskurven: je drei f32 (off, s, w), docs/module-rules.md "Fertigkeitskurve"
constexpr uint32_t WK = 0x040, MK = 0x04C;
constexpr uint32_t FK_AW = 0x058, FK_SP = 0x064, SK_AW = 0x070, SK_SP = 0x07C, AK_AW = 0x088, AK_SP = 0x094;
constexpr uint32_t KK_AW = 0x0A0, KK_SP = 0x0AC, STK_AW = 0x0B8, STK_SP = 0x0C4, BK_AW = 0x0D0, BK_SP = 0x0DC;
constexpr uint32_t FEK_AW = 0x0E8, FEK_SP = 0x0F4;
constexpr uint32_t HM = 0x100, FM = 0x10C, EM = 0x118, WM = 0x124, LM = 0x130, MM = 0x13C, BA = 0x148, BL = 0x154;
constexpr uint32_t KO = 0x160, Med = 0x16C, W_AW = 0x178, W_VW = 0x184, HR_AW = 0x190, HP_VW = 0x19C;
constexpr uint32_t P = 0x1A8, PS = 0x1B4, R_Ph = 0x1C0, R_Fe = 0x1CC, R_Ma = 0x1D8, R_Gi = 0x1E4, R_SP = 0x1F0;
constexpr uint32_t HOM = 0x127C, WT = 0x1288, WT_AW = 0x1294, WT_SP = 0x12A0;
// Gegenstände
constexpr uint32_t SpawnWeaponMin = 0x1FC, SpawnWeaponMax = 0x200;  // 25, 275: f = 25 + 2,5 Stufe
constexpr uint32_t PriceDmg = 0x204;                                // f32[3] c0, c1, c2: 300, 10, 0,4
constexpr uint32_t PriceRes = 0x210;                                // f32[3] 450, 21, 0,9
constexpr uint32_t PriceBoni = 0x21C;                               // f32[5] 100, 90, 40, 20, 7
constexpr uint32_t PriceAwVw = 0x268;                               // f32[6] A: c0, c1, c2; D: c0, c1, c2
constexpr uint32_t PriceDFe = 0x280, PriceRFe = 0x28C, PriceDMa = 0x298, PriceRMa = 0x2A4;
constexpr uint32_t PriceDGi = 0x2B0, PriceRGi = 0x2BC, PriceDPh = 0x2C8, PriceRPh = 0x2D4;
// Lebenskurve: (s, w) x 5 ab 0x2E0
constexpr uint32_t HP_sw = 0x2E0;
constexpr uint32_t skilllearn = 0x308;  // i32[6]: 3, 6, 12, 20, 30, 50
constexpr uint32_t kLotto = 0x6A4;      // i32[3]: lotto2..lotto4, the combat master's rune exchange (100, 500, 2000)
constexpr uint32_t UpgradeDrop = 0x6F8, GameSpeed = 0x6FC;
constexpr uint32_t WurfWarsch = 0x700, WurfMulti = 0x704, WurfBoss = 0x708, HarteSau = 0x70C;
// Sechserzeilen nach Schwierigkeit
constexpr uint32_t ProzAW = 0x710, ProzHP = 0x728, ProzDmg = 0x740, ProzRes = 0x758, ProzExp = 0x770;
constexpr uint32_t OffLevel = 0x788;  // i32
constexpr uint32_t RegFakHero = 0x7B4;
constexpr uint32_t WaffenAll = 0x7AC, FernAll = 0x7C0, RuestAll = 0x7D4, MagieAll = 0x7E8;  // f32[5] nach Band
constexpr uint32_t AllOverLv = 0x7FC;                                                       // i32[5]
constexpr uint32_t RunenProLevel = 0x810;  // f32[8] G, S, E, D, M, V, T, Z
constexpr uint32_t DropWaffe = 0x89C, DropRuestung = 0x8A0, DropGold = 0x8A4, DropSonst = 0x8A8;
constexpr uint32_t GoldProLevelA = 0x8AC, GoldProLevelB = 0x8B0, DropSaft = 0x8B4;
constexpr uint32_t LevelUpBoss = 0x8B8, LevelUpChamp = 0x8BC, HPFakBoss = 0x8C0, HPFakChamp = 0x8C4;
constexpr uint32_t VWFakBoss = 0x8C8, VWFakChamp = 0x8CC, AWFakBoss = 0x8D0, AWFakChamp = 0x8D4;
constexpr uint32_t FernAWMin = 0x8E0, FernAWMax = 0x8E4, FernAWProz = 0x8E8;
constexpr uint32_t RegInFight = 0x8EC, RegEnemyNear = 0x8F0, RegNoEnemy = 0x8F4;
constexpr uint32_t GoldXLev = 0x8F8, GoldX2Lev = 0x8FC;
constexpr uint32_t LevelKap = 0x98C;  // i32, Sechserzeile
constexpr uint32_t ObereEXPAnteil = 0x9A4, UnterExpAnteil = 0x9A8, ObereEXPVoll = 0x9AC, UnterExpVoll = 0x9B0;
constexpr uint32_t StartLevMulti = 0x9B4;  // i32[6], direkt nach Index
constexpr uint32_t RareGegen = 0x9D0, RareHeroReiter = 0x9D4, RareDurch = 0x9D8;
constexpr uint32_t EffectRecords = 0x9DC;  // 74 x f32[6]
constexpr uint32_t RareSlot = 0x10E4;      // f32[3] bronze, silver, gold socket: 0.1 each
constexpr uint32_t Multipfeil = 0x10F0, Teambonus = 0x1118, MinLevelFactor = 0x111C;
constexpr uint32_t RuneInventoryFactor = 0x11A4, RunesPerBoss = 0x11A8, RuneChanceFactorMax = 0x11AC;
constexpr uint32_t SlotFeasibility = 0x11B0, SlotFeasibility2 = 0x11B4;
constexpr uint32_t OffLevelProz = 0x11B8, BaseOffLevel = 0x11D0;  // i32, Sechserzeilen
// Seconds of the potions, f32[5] by difficulty from Bronze on, a row each for small, medium and large (0x5CAA60).
constexpr uint32_t kMentorSeconds = 0x1124, kAgainstUndeadSeconds = 0x1164, kPotionSecondsRow = 20;
constexpr uint32_t WurfAnzahl = 0x11E8, PricePromille = 0x11EC;
constexpr uint32_t HealingPotion = 0x11F0;  // i32[3]: 120, 200, 300
constexpr uint32_t PotionDiv = 0x11FC;      // i32, Sechserzeile? (Bronze 1, Niob 5)
constexpr uint32_t SpellFakBoss = 0x1210, SpellFakChamp = 0x1214;
constexpr uint32_t LongivityFactor = 0x121C, LongivityCombatFactor = 0x1220;
constexpr uint32_t ITBonusBigDemon = 0x1224, ITBonusDragon = 0x1228, ITBonusIce = 0x122C, ITBonusUndead = 0x1230;
constexpr uint32_t ITBonusIce03 = 0x1234, ITBonusLoromir = 0x1238, ITBonusSirithcam = 0x123C;
constexpr uint32_t ITBonusSwamp02 = 0x1240, ITBonusMedusa = 0x1244, ITBonusGiantSpider = 0x124C;
constexpr uint32_t ITBonusUnnamed = 0x1248;  // without a name in the original
constexpr uint32_t ITThrowCountBonusChamp = 0x1250, ITThrowCountBonusBoss = 0x1254;
constexpr uint32_t ITBonusBoss = 0x1258, ITBonusChamp = 0x125C, SlotProbBonusMerchant = 0x1260;
constexpr uint32_t TollwutFactor = 0x1268, MPThrowfactor = 0x126C, SchreckenBase = 0x1278;
constexpr uint32_t Painkiller = 0x12B8, Leechfactor = 0x12BC;
constexpr uint32_t kLeechOffset = 0x12C0, kLeechMinimum = 0x12C4, kLeechWithDist = 0x12C8;
constexpr uint32_t DropQuality = 0x1318, DaemonDamageBonus = 0x131C;
}  // namespace bal

// Dreiwertige Fertigkeitskurve aus Balance.bin (off, s, w).
struct SkillCurve {
    float off = 0, s = 50, w = 100;
};

class Balance {
public:
    Balance() = default;
    explicit Balance(const BalanceTable& t) : t_(&t) {}

    bool valid() const { return t_ != nullptr; }
    const BalanceTable& table() const { return *t_; }

    float f(uint32_t off) const { return t_->f32(off); }
    int32_t i(uint32_t off) const { return t_->i32(off); }
    float f(uint32_t off, int index) const { return t_->f32(off + 4u * uint32_t(index)); }
    int32_t i(uint32_t off, int index) const { return t_->i32(off + 4u * uint32_t(index)); }

    // Sechserzeile nach Schwierigkeit (0x553D70).
    float row_f(uint32_t off, Difficulty d) const { return f(off, row_index(d)); }
    int32_t row_i(uint32_t off, Difficulty d) const { return i(off, row_index(d)); }
    static int row_index(Difficulty d) { return d == Difficulty::Bronze ? 5 : int(d) - 1; }

    SkillCurve curve(uint32_t off) const { return {f(off), f(off + 4), f(off + 8)}; }

    // Wirkungssatz r0..r5 eines Bonus (0x5E22B0): 800..869 je einer, dann "unter 200", "über 999", "600..799",
    // "der Rest" (OpenSacred items.md, docs/02-data-formats.md §6.3).
    float effect_record(uint32_t effect, int k) const;

private:
    const BalanceTable* t_ = nullptr;
};

}  // namespace sacred::rules
