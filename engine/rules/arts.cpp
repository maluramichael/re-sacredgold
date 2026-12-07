#include "rules/arts.h"

#include <algorithm>
#include <cmath>

#include "rules/character.h"

namespace sacred::rules {

namespace {

// Sätze, die OpenSacred arts.md mit Zahlen nennt (Beispiele, kein vollständiger Auszug der Exe-Tabellen).
const SpellRecord kSpells[] = {
    {18, 15, 9, {14, 0, 0}, {1, 0, 0}, {30, 0, 0}, 0x1},  // IRRITATION: 15 + 9 L, Wert 0 14 + L bis 30
    {2, 40, 24, {44, 0, 0}, {1, 0, 0}, {120, 0, 0}, 0},   // STEINHAUT: 40 + 24 L, dauert 44 + L bis 120
};
const WeaponArtRecord kArts[] = {
    {1071, 10, 5, 0.75f, 0.05f, 130, 0x1},
    {1059, 10, 5, 0.75f, 0.05f, 0, 0x2},
    {1057, 5, 3, 0.8f, 0.1f, 0, 0x2},
    {1070, 5, 3, 0, 0, 0, 0x1},  // nur 8 s auf Stufe 1 belegt (Kombo 24 s = 1 + 15 + 8); 5 + 3 L vermutet
    {1002, 10, 6, 0.80f, 0.05f, 0, 0},
    {1001, 5, 3, 1.80f, 0.20f, 0, 0},
    {1000, 5, 3, 0.80f, 0.10f, 0, 0},
    {1022, 18, 12, 24.0f, 6.0f, 0, 0x20},
};

bool in(int id, int lo, int hi) {
    return id >= lo && id <= hi;
}

}  // namespace

const SpellRecord* known_spell(int id) {
    for (const SpellRecord& s : kSpells)
        if (s.id == id) return &s;
    return nullptr;
}

const WeaponArtRecord* known_weapon_art(int id) {
    for (const WeaponArtRecord& a : kArts)
        if (a.id == id) return &a;
    return nullptr;
}

bool is_weapon_art(int id) {
    return in(id, 1000, 1103);
}

float spell_regeneration(const SpellRecord& s, int level) {
    return float(level * s.regen_step + s.regen_base);
}

float weapon_art_regeneration(const WeaponArtRecord& a, int level) {
    return float(level) * a.regen_step + a.regen_base;
}

float regeneration_with_bonus(float v_level, float v_plus) {
    return std::max(v_level, v_level + (v_plus - v_level) / 2);
}

int spell_value(const SpellRecord& s, int j, int level) {
    if (j < 0 || j > 2) return 0;
    int v = int(uint16_t(s.value_step[j] * level + s.value_base[j]));
    if (s.value_cap[j] != 0) v = std::min(v, int(s.value_cap[j]));
    return v;
}

float weapon_art_damage_factor(const WeaponArtRecord& a, int level) {
    return float(level) * a.factor_step + a.factor_base;
}

float weapon_art_attack_factor(int level) {
    return 1.3f + 0.125f * float(level);
}

int art_percent(float factor) {
    return static_cast<int>(100.0 * double(factor) - 100.0 + 0.5);
}

std::vector<int> shortening_skills(int id) {
    std::vector<int> s;
    if (id == 13 || id == 15 || in(id, 17, 22) || id == 1019) s.push_back(1);
    if (id == 5 || id == 11 || id == 23 || id == 24) s.push_back(15);
    if (id == 4 || id == 27 || id == 34 || id == 35) s.push_back(16);
    if (id == 2 || id == 16 || id == 25 || id == 26) s.push_back(17);
    if (id == 1 || id == 28 || id == 29 || id == 33) s.push_back(18);
    if (id == 3 || id == 7 || in(id, 36, 42)) s.push_back(19);
    if (id == 43 || id == 1023 || id == 1025 || id == 1027 || in(id, 1029, 1041)) s.push_back(20);
    if (in(id, 1000, 1018) || id == 1020 || id == 1022 || id == 1024 || id == 1026 || id == 1028 ||
        in(id, 1042, 1046) || id == 1054 || in(id, 1057, 1076) || in(id, 1078, 1080) || in(id, 1082, 1084) ||
        id == 1089 || id == 1091 || id == 1092 || id == 1094 || in(id, 1097, 1103))
        s.push_back(25);
    if (in(id, 1047, 1053)) {
        s.push_back(26);
        s.push_back(27);
    }
    if (id == 43 || id == 1022 || in(id, 1030, 1037)) s.push_back(28);
    if (in(id, 1085, 1087) || in(id, 55, 59)) {
        s.push_back(29);
        s.push_back(31);
    }
    if (in(id, 60, 67)) s.push_back(32);
    return s;
}

SkillCurve shortening_curve(const Balance& b, int skill) {
    switch (skill) {
        case 1:
            return b.curve(bal::HM);
        case 15:
            return b.curve(bal::FM);
        case 16:
            return b.curve(bal::WM);
        case 17:
            return b.curve(bal::EM);
        case 18:
            return b.curve(bal::LM);
        case 19:
            return b.curve(bal::MM);
        case 26:
            return b.curve(bal::BA);
        case 28:
            return b.curve(bal::BL);
        case 29:
            return b.curve(bal::WT);
        case 32:
            return b.curve(bal::HOM);
        default:
            return b.curve(bal::KO);  // 20, 25, 27, 31
    }
}

float shortened_regeneration(const Balance& b, float t, int art_id, const std::vector<std::pair<int, int>>& skills) {
    for (int sk : shortening_skills(art_id))
        for (const auto& s : skills)
            if (s.first == sk && s.second > 0) t = t / (1.0f + skill_curve(shortening_curve(b, sk), s.second) / 100.0f);
    return std::max(1.0f, t);
}

float spell_regen_speed(int a4, float bonus813) {
    return std::max(0.0f, (1.0f + bonus813 / 100.0f) * (1.0f + float(a4) / 100.0f));
}

float art_regen_speed(int a3, float bonus814) {
    return std::max(0.0f, (1.0f + bonus814 / 100.0f) * (1.0f + float(a3) / 100.0f));
}

int npc_art_level(const Balance& b, int level, bool boss, bool champion) {
    const int l = level / 5 + 1;
    if (boss) return static_cast<int>(float(l) * b.f(bal::SpellFakBoss));
    if (champion) return static_cast<int>(float(l) * b.f(bal::SpellFakChamp));
    return l;
}

namespace {
// Art (Zauber/Waffenkunst) und Gruppe einer Kunst für use_art.
int art_kind(int id) {
    return (is_weapon_art(id) && id != 1019 && !in(id, 1085, 1087)) ? 2 : 1;
}
int art_group(int id) {
    if (in(id, 1047, 1053)) return 1;
    if (in(id, 1030, 1037)) return 2;
    return 0;
}
}  // namespace

void use_art(std::vector<ArtSlot>& arts, size_t index) {
    if (index >= arts.size()) return;
    const ArtSlot used = arts[index];
    for (ArtSlot& a : arts) {
        if (art_kind(a.id) != art_kind(used.id) || art_group(a.id) != art_group(used.id)) continue;
        a.remaining = std::min(a.time, a.remaining + used.time);
    }
}

void tick_arts(std::vector<ArtSlot>& arts, float spell_speed, float art_speed, float dt) {
    for (ArtSlot& a : arts) {
        const float speed = art_kind(a.id) == 1 ? spell_speed : art_speed;
        a.remaining = std::clamp(a.remaining - a.factor * speed * dt, 0.0f, a.time);
    }
}

float combo_time(const std::vector<float>& steps) {
    float t = 1.0f;
    for (float s : steps) t += s;
    return t < 0.001f ? 1.0f : t;
}

float combo_speed(const std::vector<int>& attrs) {
    if (attrs.empty()) return 1.0f;
    float sum = 0;
    for (int a : attrs) sum += float(a);
    return 1.0f + sum / float(attrs.size()) / 100.0f;
}

}  // namespace sacred::rules
