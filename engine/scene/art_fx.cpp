#include "scene/art_fx.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "game/combat.h"
#include "game/game.h"
#include "game/session.h"

namespace sacred::scene {
namespace {

// Zeit zwischen zwei Wellen der Daueranzeigen (Flächen, Geschosse).
constexpr double kEvery = 0.08;

using L = ParticleLook;
using S = FxShape;

// Reihenfolge wie Fx. Felder: Bild, Form, mal Ereignis, Anzahl, Halbmesser, z0, z_spread, push, vxy, vz, vz_spread, g,
// g_spread, Größe, Spreizung, Größenrate, Lebensrate, Drehung, Farbe (0: die des Ereignisses).
const FxPreset kPresets[size_t(Fx::Count)] = {
    // None
    {L::Sparks06, S::Burst, false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, -200, 0, 0},
    // HitSera: 843, 151 blaue Funken (127, 127, 255): g 180 +- 40, Größe 6 +- 1 um 4 je Sekunde kleiner,
    // Geschwindigkeit
    // (0, 0, 60) +- 40, Ort +- 10, Leben 1,275 s (effects.md "The hit sparks", 0x78F180 und die vier Verwandten)
    {L::Sparks06, S::Burst, false, 151, 10, 35, 20, 0, 40, 60, 40, 180, 40, 6, 1, -4, -200, 0, 0x7F7FFF},
    // HitGreenBig: 842, 600 grüne (127, 255, 127)
    {L::Sparks06, S::Burst, false, 600, 10, 35, 20, 0, 40, 60, 40, 180, 40, 6, 1, -4, -200, 0, 0x7FFF7F},
    // HitGreen: 860, 152 grüne
    {L::Sparks06, S::Burst, false, 152, 10, 35, 20, 0, 40, 60, 40, 180, 40, 6, 1, -4, -200, 0, 0x7FFF7F},
    // HitVamp: 862, 250 rote (255, 127, 127) aus PARTICLE_GLOW07 (hier GLOW03, das Bild ist nicht gewandelt)
    {L::Glow03, S::Burst, false, 250, 10, 35, 20, 0, 40, 60, 40, 180, 40, 6, 1, -4, -200, 0, 0xFF7F7F},
    // HitDark: 864, 153 gelbe (255, 255, 127)
    {L::Sparks06, S::Burst, false, 153, 10, 35, 20, 0, 40, 60, 40, 180, 40, 6, 1, -4, -200, 0, 0xFFFF7F},
    // ChargeSera: 844 für 1018, SPARK07, Größe 3 +- 0,3, Geschwindigkeit 0 +- 45, Leben 0,85 s (effects.md "The
    // Seraphim's
    // casts")
    {L::Sparks07, S::Burst, false, 130, 6, 55, 10, 0, 45, 0, 45, 0, 0, 3, 0.3f, 0, -300, 0, 0xA0A0FF},
    // BoltsSera: 844 für 1019, 200 Funken der Größe 2,5, Geschwindigkeit 0 +- 60, Leben fällt um 400 je Sekunde
    {L::Sparks06, S::Burst, false, 200, 4, 45, 20, 0, 60, 0, 60, 0, 0, 2.5f, 0, 0, -400, 0, 0x8080FF},
    // ImpactBlue (eigene Festlegung)
    {L::Sparks06, S::Burst, false, 40, 5, 30, 20, 0, 50, 30, 40, 60, 20, 3.5f, 1, -3, -220, 0, 0x80B0FF},
    // TrailBfg, TrailRail: Spur der Geschosse (eigene Festlegung; 875 und 801 haben eigene Geometrie)
    {L::Glow03, S::Burst, false, 2, 3, 50, 6, 0, 6, 6, 6, -10, 0, 8, 2, -4, -240, 0, 0},
    {L::Sparks06, S::Burst, false, 3, 2, 50, 4, 0, 8, 0, 6, 0, 0, 3, 0.5f, -2, -300, 0, 0x60A0FF},
    // DustRing: Staub der Landung (eigene Festlegung)
    {L::Cloud01, S::Ring, true, 36, 0.75f, 3, 3, 70, 6, 6, 4, 0, 0, 12, 2, 14, -200, 1.5f, 0xD8C8A0},
    // LightningColumn, LightningFlash: Blitz (798, FX_LIGHTSTRIKE06 mit SPARK06 und Glühen; Form eigene Festlegung)
    {L::Sparks06, S::Column, false, 80, 7, 0, 270, 0, 8, 0, 20, 0, 0, 7, 2, -7, -380, 0, 0xCFE0FF},
    {L::Glow03, S::Burst, false, 6, 4, 18, 8, 0, 6, 0, 6, 0, 0, 24, 4, -30, -500, 0, 0xE0EAFF},
    // HealRise, ManaRise: 784 (SPARK02), 835 und 836 (Glühen), steigende Funken um den Körper
    {L::Sparks02, S::Ring, false, 80, 20, 0, 12, 0, 2, 22, 8, -25, 8, 4.5f, 1, -2, -130, 0, 0x60FF60},
    {L::Sparks02, S::Ring, false, 80, 20, 0, 12, 0, 2, 22, 8, -25, 8, 4.5f, 1, -2, -130, 0, 0x6090FF},
    // ShieldRing: Lichtschild 819 (FX_SHIELD)
    {L::Glow03, S::Ring, false, 48, 30, 0, 40, 0, 0, 18, 6, -10, 5, 6, 1, -3, -110, 0, 0xA0C0FF},
    // FaithColumn: Glaubensstärke 818 (Lichtschläge, Glühen)
    {L::Glow03, S::Column, false, 70, 14, 0, 90, 0, 3, 40, 10, -25, 8, 6, 1.5f, -2, -100, 0, 0xFFD040},
    // HolyZone, HolyGround: Himmelsleuchten 804 (GLOW03, Wendel)
    {L::Sparks06, S::Ring, true, 8, 0.9f, 0, 6, 0, 2, 55, 15, -30, 10, 4, 1, -3, -160, 0, 0xFFF0A0},
    {L::Glow03, S::Disc, true, 60, 0.8f, 0, 6, 0, 0, 70, 20, -45, 10, 8, 2, -4, -140, 0, 0xFFF0A0},
    // BladesZone: Lichtklingen 814 (GLOW01, GLOW03, SPARK06)
    {L::Sparks06, S::Ring, true, 6, 1.0f, 0, 30, 0, 3, 20, 8, -20, 8, 4.5f, 1, -2.5f, -150, 0, 0xA8C8FF},
    // LightZone: Licht 817 (GLOW03)
    {L::Glow03, S::Disc, true, 2, 0.9f, 2, 30, 0, 2, 6, 4, -4, 2, 15, 3, -2, -90, 0, 0xFFFFD0},
    // StirUp: Irritation 816 (SPARK06)
    {L::Sparks06, S::Ring, false, 60, 14, 40, 30, 0, 4, 10, 6, -25, 8, 3.5f, 1, -2, -130, 0, 0xFFE8B0},
    // ConvertColumn: Bekehrung 806 (GLOW01, GLOW03)
    {L::Glow03, S::Column, false, 50, 10, 0, 80, 0, 3, 30, 8, -20, 6, 7, 1.5f, -3, -110, 0, 0xFFD040},
    // StoneSkin: Steinhaut 769 (Lichtschläge)
    {L::Glow03, S::Ring, false, 40, 26, 0, 50, 0, 1, 30, 8, -15, 6, 6, 1, -3, -110, 0, 0xC8B080},
    // FireTrail, FireImpact: Feuerball 778 und 776 (GLOW01, FIRE01)
    {L::Glow01, S::Burst, false, 3, 4, 50, 6, 0, 8, 8, 8, -20, 8, 7, 1.5f, -4, -200, 0, 0xFF8A20},
    {L::Sparks06, S::Burst, false, 70, 6, 25, 20, 0, 70, 60, 40, 120, 30, 4.5f, 1, -3, -190, 0, 0xFF9030},
    // IceTrail: Eissplitter 839 (SPARK07)
    {L::Sparks07, S::Burst, false, 2, 3, 50, 8, 0, 6, 6, 6, 10, 4, 4, 1, -2, -200, 0, 0xA0E0FF},
    // WindTrail: Wirbelwind 831 (CLOUD01)
    {L::Cloud01, S::Burst, false, 2, 4, 45, 10, 0, 8, 4, 4, 0, 0, 6, 1, 10, -250, 2, 0xB0C8A0},
    // FrostZone: Frostring 840 (SPARK02, Eisberge)
    {L::Sparks07, S::Ring, true, 4, 1.0f, 0, 10, 0, 2, 14, 5, -8, 4, 4.5f, 1, -2, -160, 0, 0xA0D8FF},
    // FireZone: Feuerspirale 790, Fegefeuer 820 (FIRE02, FIRE09, GLOW03)
    {L::Glow01, S::Disc, true, 3, 1.0f, 0, 6, 0, 3, 25, 8, -40, 10, 8, 2, -5, -200, 0, 0xFF8030},
    // PhaseColumn: Phasen 774 und 775 (SPARK02, 500 Funken)
    {L::Sparks02, S::Column, false, 110, 14, 0, 80, 0, 3, 40, 10, -20, 6, 5, 1, -2, -170, 0, 0xB0A0FF},
    // WaterAura: Wasserform 783 (FX_SUPERFLUID)
    {L::Glow03, S::Ring, false, 50, 24, 0, 40, 0, 1, 25, 8, -10, 5, 6, 1, -3, -120, 0, 0x60B0FF},
    // StoneHold: Fleischstein 822
    {L::Cloud01, S::Burst, false, 16, 14, 10, 40, 0, 6, 4, 4, 0, 0, 8, 2, 8, -200, 1, 0xA0A0A0},
    // RuneColumn: Bannkreis 805 (GROUNDSYMBOL)
    {L::Glow03, S::Column, false, 20, 6, 0, 50, 0, 2, 20, 6, -10, 4, 5, 1, -2.5f, -150, 0, 0xE0E0E0},
    // FearColumn: Höllenfurcht 1012 (effects.md "The fear"): eine goldene Lichtsäule (GLOW01 in 255, 162, 102) über
    // orangem Glühen, hier als Säule aus Teilchen (eigene Festlegung der Form)
    {L::Glow01, S::Column, false, 6, 8, 0, 120, 0, 2, 26, 8, -10, 4, 9, 2, -2, -90, 0, 0xFFA266},
    // CometHead, CometTail, ChangeFire, ChangeSparks: change of the Vampiress (1022, 1023), look and times from
    // gameplay footage: red balls with tails turning yellow, then a column of fire that rises off her and ends in
    // sparks
    {L::Glow03, S::Burst, false, 3, 2, -2, 4, 0, 3, 0, 3, 0, 0, 13, 3, -14, -420, 0, 0xFF3050},
    {L::Sparks06, S::Burst, false, 4, 3, -3, 6, 0, 7, 4, 6, 14, 6, 6, 1.5f, -3, -210, 0, 0xFFC040},
    {L::Glow01, S::Column, false, 70, 14, 0, 70, 0, 5, 55, 20, -30, 10, 13, 3, -9, -260, 0, 0xFF6040},
    {L::Sparks06, S::Column, false, 90, 18, 0, 90, 0, 14, 45, 20, 10, 10, 5, 1.5f, -2, -170, 0, 0xFFE070},
    // AuraRise, ImpactBurst, ZoneGlow, BoltGlow: allgemein, in der Farbe des Ereignisses
    {L::Sparks06, S::Ring, false, 60, 22, 0, 10, 0, 2, 22, 8, -25, 8, 4.5f, 1, -2, -150, 0, 0},
    {L::Sparks06, S::Burst, false, 50, 6, 20, 20, 0, 60, 50, 40, 120, 30, 4, 1, -3, -200, 0, 0},
    {L::Glow03, S::Ring, true, 3, 1.0f, 0, 6, 0, 2, 18, 6, -15, 5, 6, 1, -3, -170, 0, 0},
    {L::Glow03, S::Burst, false, 2, 3, 50, 6, 0, 6, 6, 6, -10, 0, 7, 1.5f, -4, -260, 0, 0},
};

const char* const kNames[size_t(Fx::Count)] = {
    "None",       "HitSera",    "HitGreenBig",   "HitGreen",    "HitVamp",      "HitDark",         "ChargeSera",
    "BoltsSera",  "ImpactBlue", "TrailBfg",      "TrailRail",   "DustRing",     "LightningColumn", "LightningFlash",
    "HealRise",   "ManaRise",   "ShieldRing",    "FaithColumn", "HolyZone",     "HolyGround",      "BladesZone",
    "LightZone",  "StirUp",     "ConvertColumn", "StoneSkin",   "FireTrail",    "FireImpact",      "IceTrail",
    "WindTrail",  "FrostZone",  "FireZone",      "PhaseColumn", "WaterAura",    "StoneHold",       "RuneColumn",
    "FearColumn", "CometHead",  "CometTail",     "ChangeFire",  "ChangeSparks", "AuraRise",        "ImpactBurst",
    "ZoneGlow",   "BoltGlow"};

constexpr FxPair kNone{};

// Je Kunst, was läuft: first, last, self, there, hit, zone, trail. Besondere Einträge vor den allgemeinen am Ende. Die
// Kennungen: Zauber 1 bis 72, Waffenkünste ab 1000 (docs/module-combat.md; Gruppen zu vier: 1057 bis 1060 Gladiator,
// 1061 bis 1064 Waldelfe, 1065 bis 1068 Dunkelelfe, 1069 bis 1072 Seraphim, 1073 bis 1076 und 1038 bis 1041 Vampirin,
// 1078 bis 1081 Zwerg, 1090 bis 1093 Dämonin, 1000 bis 1002 und 1009 Magier).
const ArtFxSpec kSpecs[] = {
    // ---- Seraphim: Waffenkünste ----
    {1017, 1017, kNone, {Fx::DustRing}, {Fx::HitSera}, kNone, kNone},
    {1003, 1003, kNone, {Fx::DustRing}, {Fx::HitSera}, kNone, kNone},
    {1018, 1018, {Fx::ChargeSera}, {Fx::ImpactBlue}, kNone, kNone, {Fx::TrailBfg}},
    {1019, 1019, {Fx::BoltsSera}, {Fx::ImpactBlue}, kNone, kNone, {Fx::TrailRail}},
    {1020, 1020, kNone, kNone, {Fx::HitSera}, kNone, kNone},
    {1054, 1054, kNone, kNone, {Fx::HitSera}, kNone, kNone},
    {1069, 1072, kNone, kNone, {Fx::HitSera}, kNone, kNone},
    {1000, 1001, kNone, kNone, {Fx::HitSera}, kNone, kNone},
    // ---- Seraphim: Zauber ----
    {13, 13, kNone, {Fx::LightningColumn, Fx::LightningFlash}, kNone, kNone, kNone},
    {33, 33, kNone, {Fx::LightningColumn, Fx::LightningFlash}, kNone, kNone, kNone},
    {15, 15, kNone, {Fx::HolyGround}, kNone, {Fx::HolyZone}, kNone},
    {17, 17, {Fx::AuraRise}, kNone, kNone, {Fx::BladesZone}, kNone},
    {18, 18, kNone, {Fx::StirUp}, kNone, kNone, kNone},
    {19, 19, kNone, {Fx::ConvertColumn}, kNone, kNone, kNone},
    {20, 20, {Fx::AuraRise}, kNone, kNone, {Fx::LightZone}, kNone},
    {21, 21, {Fx::FaithColumn}, kNone, kNone, kNone, kNone},
    {22, 22, {Fx::ShieldRing}, kNone, kNone, kNone, kNone},
    {2, 2, {Fx::StoneSkin}, kNone, kNone, kNone, kNone},
    {7, 7, {Fx::HealRise}, kNone, kNone, kNone, kNone},
    {42, 42, {Fx::HealRise}, kNone, kNone, kNone, kNone},
    {32, 32, {Fx::HealRise}, kNone, kNone, kNone, kNone},
    {31, 31, {Fx::ManaRise}, kNone, kNone, kNone, kNone},
    // ---- Magier ----
    {5, 5, kNone, {Fx::FireImpact}, kNone, kNone, {Fx::FireTrail}},
    {1, 1, {Fx::PhaseColumn}, {Fx::PhaseColumn}, kNone, kNone, kNone},
    {4, 4, {Fx::WaterAura}, kNone, kNone, kNone, kNone},
    {11, 11, kNone, kNone, kNone, {Fx::FireZone}, kNone},
    {23, 23, kNone, kNone, kNone, {Fx::FireZone}, kNone},
    {16, 16, kNone, {Fx::RuneColumn}, kNone, kNone, kNone},
    {25, 25, kNone, {Fx::StoneHold}, kNone, kNone, kNone},
    {29, 29, kNone, kNone, kNone, kNone, {Fx::WindTrail}},
    {34, 34, kNone, kNone, kNone, kNone, {Fx::IceTrail}},
    {35, 35, kNone, kNone, kNone, {Fx::FrostZone}, kNone},
    // ---- Dämonin: Höllenfurcht, fünf Säulen ----
    {67, 67, {Fx::AuraRise}, kNone, kNone, {Fx::FearColumn, Fx::ZoneGlow}, kNone},
    // ---- Treffer der Klassen (effects.md "The hit sparks"): 842 grün 600, 860 grün 152, 862 rot, 864 gelb ----
    {1057, 1060, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1012, 1012, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1014, 1014, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1078, 1081, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1084, 1084, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1090, 1092, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1041, 1041, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1076, 1076, kNone, kNone, {Fx::HitGreenBig}, kNone, kNone},
    {1061, 1063, kNone, kNone, {Fx::HitGreen}, kNone, kNone},
    {1002, 1002, kNone, kNone, {Fx::HitGreen}, kNone, kNone},
    {1073, 1075, kNone, kNone, {Fx::HitVamp}, kNone, kNone},
    {1038, 1040, kNone, kNone, {Fx::HitVamp}, kNone, kNone},
    {1065, 1068, kNone, kNone, {Fx::HitDark}, kNone, kNone},
    // ---- allgemein: Zauber und Künste der übrigen Klassen in der Farbe, die die Kunst vorgibt ----
    {1, 72, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1004, 1008, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1010, 1016, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1022,
     1023,
     {Fx::ChangeFire, Fx::ChangeSparks},
     {Fx::AuraRise},  // the sun burns her, the time runs out
     kNone,
     kNone,
     {Fx::CometHead, Fx::CometTail}},
    {1024, 1037, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1042, 1053, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1082, 1089, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
    {1094, 1103, {Fx::AuraRise}, {Fx::ImpactBurst}, kNone, {Fx::ZoneGlow}, {Fx::BoltGlow}},
};

const FxPair& pick(const ArtFxSpec& s, game::ArtFx::Role role) {
    return role == game::ArtFx::Role::Self ? s.self : role == game::ArtFx::Role::Hit ? s.hit : s.there;
}

}  // namespace

const FxPreset& fx_preset(Fx fx) {
    return kPresets[size_t(fx)];
}

const char* fx_name(Fx fx) {
    return kNames[size_t(fx)];
}

const ArtFxSpec* art_fx_spec(int art) {
    for (const ArtFxSpec& s : kSpecs)
        if (art >= s.first && art <= s.last) return &s;
    return nullptr;
}

size_t art_fx_table_size() {
    return sizeof(kSpecs) / sizeof(kSpecs[0]);
}

const ArtFxSpec* art_fx_table_at(size_t index) {
    return index < art_fx_table_size() ? &kSpecs[index] : nullptr;
}

bool art_draws_fx(int art, game::ArtVisual::Kind kind) {
    const ArtFxSpec* s = art_fx_spec(art);
    if (!s) return false;
    switch (kind) {
        case game::ArtVisual::Kind::Ring:
            return s->zone.any();
        case game::ArtVisual::Kind::Bolt:
            return s->trail.any();
        case game::ArtVisual::Kind::Burst:
        default:
            return s->self.any() || s->there.any();
    }
}

int ArtEffects::apply(Particles& particles, const game::ArtFx& e) {
    const ArtFxSpec* s = art_fx_spec(e.art);
    if (!s) return 0;
    const FxPair& pair = pick(*s, e.role);
    int n = 0;
    for (const Fx fx : {pair.a, pair.b})
        if (fx != Fx::None && particles.emit_preset(fx_preset(fx), e.color, e.x, e.y, e.height, e.radius)) ++n;
    return n;
}

int ArtEffects::update(Particles& particles, game::GameSession& session, double dt,
                       const std::vector<game::ArtVisual>& others) {
    if (!session.has_combat()) return 0;
    game::HeroArts& arts = session.combat().arts();
    const int floor = session.game().hero().floor;
    int n = 0;
    for (const game::ArtFx& e : arts.take_fx())
        if (e.floor == floor) n += apply(particles, e);
    clock_ += dt;
    if (clock_ < kEvery) return n;
    clock_ = std::fmod(clock_, kEvery);
    return n + wave(particles, arts.visuals(), floor) + wave(particles, others, floor);
}

int ArtEffects::wave(Particles& particles, const std::vector<game::ArtVisual>& visuals, int floor) {
    int n = 0;
    for (const game::ArtVisual& v : visuals) {
        if (v.floor != floor || v.kind == game::ArtVisual::Kind::Burst) continue;
        const ArtFxSpec* s = art_fx_spec(v.art);
        if (!s) continue;
        const bool ring = v.kind == game::ArtVisual::Kind::Ring;
        const FxPair& pair = ring ? s->zone : s->trail;
        for (const Fx fx : {pair.a, pair.b}) {
            if (fx == Fx::None) continue;
            FxPreset p = fx_preset(fx);
            // Große Flächen brauchen mehr Teilchen je Welle (bis zu dreimal so viele).
            if (ring && p.scale_radius) p.count = int(double(p.count) * std::clamp(v.radius / 120.0, 1.0, 3.0));
            if (particles.emit_preset(p, v.color, v.x, v.y, v.height, v.radius)) ++n;
        }
    }
    return n;
}

}  // namespace sacred::scene
