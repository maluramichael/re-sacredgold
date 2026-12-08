// Zeilen der Boni und Sets im Tooltip (hud_text.h). Bonusplätze nach OpenSacred docs/re/inventory.md "The bonuses'
// lines" (0x5C4450), Gegnerklassen nach der Tabelle der Exe 0x8EB7A0. Die Setzeilen kommen aus denselben Zeilen,
// die die Werte rechnen (rules/item_sets.h): angezeigt wird nur, was wirkt.
#include <algorithm>
#include <cmath>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/arts.h"
#include "rules/item_sets.h"

namespace sacred::hud {
namespace {

constexpr uint32_t kBonus = 0xff449beau, kRare = 0xffd8ab30u, kSet = 0xffffd070u, kWorn = 0xff15ff25u,
                   kMissing = 0xffff0000u;
constexpr uint32_t kKind[4] = {0xffffffa0u, 0xffffa0a0u, 0xffa0a0ffu, 0xffa0ffa0u};
const char* const kResist[4] = {"INVENTAR_RES_PHYSICAL", "INVENTAR_RES_FIRE", "INVENTAR_RES_MAGIC",
                                "INVENTAR_RES_POISON"};

std::string plus(int v) {
    return (v >= 0 ? "+" : "") + std::to_string(v);
}

std::string art_name(const GameData& gd, int id) {
    int text = 0;
    if (const rules::WeaponArtRecord* w = rules::known_weapon_art(id)) text = w->name;
    if (const rules::SpellRecord* s = rules::known_spell(id)) text = s->name;
    const std::string n = text ? gd.texts.text_by_name(std::to_string(text)) : std::string();
    return n.empty() ? std::to_string(id) : n;
}

// Text der Wirkungen mit fester Nummer; percent: "+v%".
uint32_t effect_text(int e, bool& percent) {
    static const int plain[][2] = {{811, 1100}, {812, 1098}, {815, 1090}, {816, 1092}, {817, 1091},
                                   {818, 1093}, {819, 1094}, {820, 1095}, {840, 1124}, {844, 1138},
                                   {845, 1137}, {849, 1136}, {853, 1130}, {859, 1132}, {865, 1133}};
    static const int share[][2] = {{813, 1148}, {814, 1149}, {841, 1125}, {842, 1127}, {843, 1128}, {846, 1238},
                                   {847, 1139}, {848, 1140}, {850, 1141}, {851, 1142}, {852, 1129}, {855, 1150},
                                   {856, 1143}, {857, 1151}, {866, 1134}, {867, 1135}};
    percent = false;
    for (const auto& p : plain)
        if (p[0] == e) return uint32_t(p[1]);
    percent = true;
    for (const auto& p : share)
        if (p[0] == e) return uint32_t(p[1]);
    return 0;
}

std::string bonus_line(const GameData& gd, uint32_t word, uint16_t cond, int v, uint32_t& color) {
    const int e = int(word & 0xFFFF), attr = int((word >> 16) & 0xFF);
    const auto num = [&gd](uint32_t n) { return res_text(gd, n); };
    const auto key = [&gd](const char* k) { return gd.texts.text_by_name(k); };
    static const uint32_t attr_text[7] = {0, 1090, 1092, 1091, 1093, 1094, 1095};
    const std::string by = attr >= 1 && attr <= 6 ? "% " + num(attr_text[attr]) : std::string();
    color = e >= 840 && e <= 868 && e != 854 ? kRare : kBonus;
    if (e == 0) return {};
    if (e < 200 || e >= 1000) return art_name(gd, e) + ": " + plus(v);
    if (e >= 600 && e <= 798) return num(uint32_t(e + 8800)) + ": " + plus(v);
    if (e >= 801 && e <= 804) {
        color = kKind[e - 801];
        if (cond & 0x8000) return key(kResist[e - 801]) + ": " + plus(v) + (by.empty() ? "%" : by);
        return num(1154) + " " + num(uint32_t(1078 + e - 801)) + ": " + plus(v) + by;
    }
    if (e >= 805 && e <= 808) {
        color = kKind[e - 805];
        if (cond & 0x8000) return key(kResist[e - 805]) + ": " + plus(v) + "%";
        const uint32_t what = (cond & 0x4000) ? 1087u : (cond & 0x2000) ? 1088u : 1076u;
        return num(uint32_t(1078 + e - 805)) + " " + num(what) + ": " + plus(v) + "%";
    }
    if (e == 809 || e == 810) {
        const std::string a = attr >= 1 && attr <= 6 ? " " + num(attr_text[attr]) : std::string();
        return plus(v) + "%" + a + " " + num(1110) + " " + num(e == 809 ? 1074u : 1075u);
    }
    static const std::pair<int, const char*> rare[] = {{858, "UI_RARE_MAGIEABWEHR"},
                                                       {861, "UI_RARE_STONEWALL"},
                                                       {862, "UI_RARE_SCHOCK"},
                                                       {863, "UI_RARE_EXORZIST"},
                                                       {868, "UI_RARE_ALCHEMIE"}};
    for (const auto& r : rare)
        if (r.first == e) return key(r.second) + ": " + plus(v);
    if (e == 860) return key("UI_RARE_SCHADEN") + ": " + plus(v) + "%";
    if (e == 864) return num(1144);
    bool percent = false;
    const uint32_t t = effect_text(e, percent);
    return t ? num(t) + ": " + plus(v) + (percent ? "%" : "") : std::string();
}

std::string set_line(const GameData& gd, const rules::SetBonus& b, rules::Difficulty d, const rules::CombatBlock& blk) {
    using F = rules::SetField;
    const auto num = [&gd](uint32_t n) { return res_text(gd, n); };
    const float value = rules::set_bonus_value(b, d);
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
    const int v = int(value), pct = int(value * 100.0f + 0.5f);
    const size_t k = b.param < 4 ? b.param : 0;
    switch (b.field) {
        case F::Attribute:
            return num(uint32_t(1090 + b.param)) + ": " + plus(v);
        case F::Skill:
            return num(uint32_t(9399 + b.param)) + ": " + plus(v);
        case F::Art: {
            std::string s;
            for (int a = b.param; a <= b.last; ++a) s += (s.empty() ? "" : ", ") + art_name(gd, a);
            return s + ": " + plus(v);
        }
        case F::AllArts:
            return num(1137) + ": " + plus(v);
        case F::AttackSpeed:
            return num(1100) + ": " + plus(v);
        case F::PaceFactor:
            return num(1098) + ": " + plus(pct - 100) + "%";
        case F::AttackFactor:
            return num(1074) + ": " + plus(pct) + "%";
        case F::DefenseFactor:
            return num(1075) + ": " + plus(pct) + "%";
        case F::DamageFactor:
            return num(uint32_t(1078 + k)) + " " + num(1076) + ": " + plus(pct) + "%";
        case F::WeaponFactor:
            return num(uint32_t(1078 + k)) + " " + num(1087) + ": " + plus(pct) + "%";
        case F::SpellFactor:
            return num(1088) + " " + num(1076) + ": " + plus(pct) + "%";
        case F::ResistFactor:
            return gd.texts.text_by_name(kResist[k]) + ": " + plus(pct) + "%";
        case F::Resist:
            return gd.texts.text_by_name(kResist[k]) + ": " + plus(v);
        case F::SpellRegen:
            return num(1148) + ": " + plus(pct) + "%";
        case F::HealthPercent:
            return num(1073) + ": " + plus(v) + "%";
        case F::StrengthDamage:
            return num(1154) + ": +" + std::to_string(v) + "% " + num(1090);
        case F::Equalize: {
            const int a0 = blk.attributes[rules::kStrength];
            return num(1176) + ": " + std::to_string(a0 / 2) + "-" + std::to_string(a0) + ", " + num(1177) + ": " +
                   std::to_string(blk.attributes[rules::kEndurance]);
        }
        case F::Critical:
            return num(1132) + ": " + plus(v) + "%";
        case F::Luck:
            return num(1124) + ": " + plus(pct) + "%";
        case F::Experience:
            return num(1071) + ": " + plus(pct) + "%";
    }
    return {};
}

}  // namespace

void add_bonus_lines(const GameData& gd, const ItemValues& v, std::vector<TipLine>& out) {
    // Gegnerklassen 1..12 (0x8EB7A0).
    static const uint32_t against[13] = {0, 1184, 1187, 1178, 1196, 1180, 1179, 1185, 1186, 1182, 1181, 1188, 1189};
    for (int s = 0; s < 8; ++s) {
        uint32_t color = kBonus;
        std::string line = bonus_line(gd, v.bonus_effect[s], v.bonus_condition[s], v.bonus_value[s], color);
        if (line.empty()) continue;
        const int opp = v.bonus_condition[s] & 0xFF, cls = (v.bonus_condition[s] >> 8) & 0xF;
        std::string who;
        if (opp >= 1 && opp <= 12) who = res_text(gd, against[opp]);
        if (opp == 0x80) who = gd.texts.text_by_name("RES_GEG_FERNK");
        if (opp == 0x81) who = gd.texts.text_by_name("RES_GEG_REITER");
        if (!who.empty()) line = res_text(gd, 1161) + " " + who + " " + line;
        if (cls >= 1 && cls <= 9) line = res_text(gd, uint32_t(cls)) + ": " + line;
        out.push_back({line, color});
    }
}

void add_set_lines(const GameData& gd, uint32_t type, const game::HeroCharacter& hero, std::vector<TipLine>& out) {
    const rules::SetIndex sets(gd.sets);
    const int set = sets.set_of(type);
    if (!set) return;
    const auto& worn = hero.sheet().equipment_types;
    for (uint32_t piece : sets.pieces(set)) {
        const bool on = std::find(worn.begin(), worn.end(), piece) != worn.end();
        out.push_back({gd.texts.text_by_number(piece), on ? kWorn : kMissing});
    }
    const auto it = hero.set_counts().find(set);
    const int count = it == hero.set_counts().end() ? 0 : it->second;
    for (const rules::SetBonus& b : rules::active_set_bonuses(set, count)) {
        const std::string s = set_line(gd, b, hero.difficulty(), hero.block());
        if (!s.empty()) out.push_back({s, kSet});
    }
}

}  // namespace sacred::hud
