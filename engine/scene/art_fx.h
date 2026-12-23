#pragma once
// Wirkungen der Kampfkünste und Zauber aus Teilchen (#3713, docs/module-game.md "Wirkungen der Künste"): eine Tabelle
// sagt je Kunst, welcher Satz (FxPreset, scene/particles.h) wann läuft, und ArtEffects macht aus den Ereignissen
// (game::ArtFx) und den Daueranzeigen (game::ArtVisual) des Helden die Systeme der Teilchen. Die Spiellogik kennt nur
// die Kunst und den Ort; welche Bilder dazu laufen, steht allein hier, als Daten.
//
// Welche Systeme, Texturen und Zahlen das Original je Kunst nimmt, steht in OpenSacred docs/re/effects.md (am Code der
// GOG-Exe 2.28 gelesen: "The hit sparks", "The casts' sights", "The Seraphim's casts", Tabelle der Zauber in arts.md
// "The spells' executor"); die Sätze der Treffer und der Ladung der Seraphim haben diese Zahlen, die übrigen sind
// eigene Festlegungen in dessen Farben und Größenordnungen (docs/module-game.md nennt sie).
#include <cstdint>
#include <vector>

#include "game/arts.h"
#include "scene/particles.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

// Die Sätze. None: nichts.
enum class Fx : uint8_t {
    None,
    // Treffer (OpenSacred "The hit sparks": 843, 842, 860, 862, 864)
    HitSera,
    HitGreenBig,
    HitGreen,
    HitVamp,
    HitDark,
    // Seraphim
    ChargeSera,
    BoltsSera,
    ImpactBlue,
    TrailBfg,
    TrailRail,
    DustRing,
    LightningColumn,
    LightningFlash,
    HealRise,
    ManaRise,
    ShieldRing,
    FaithColumn,
    HolyZone,
    HolyGround,
    BladesZone,
    LightZone,
    StirUp,
    ConvertColumn,
    StoneSkin,
    // Magier und andere
    FireTrail,
    FireImpact,
    IceTrail,
    WindTrail,
    FrostZone,
    FireZone,
    PhaseColumn,
    WaterAura,
    StoneHold,
    RuneColumn,
    FearColumn,
    // Vampiress: change of form
    CometHead,
    CometTail,
    ChangeFire,
    ChangeSparks,
    // allgemein, in der Farbe des Ereignisses
    AuraRise,
    ImpactBurst,
    ZoneGlow,
    BoltGlow,
    Count
};

const FxPreset& fx_preset(Fx fx);
const char* fx_name(Fx fx);

// Zwei Sätze zugleich (zum Beispiel Säule und Blitz).
struct FxPair {
    Fx a = Fx::None;
    Fx b = Fx::None;
    bool any() const { return a != Fx::None || b != Fx::None; }
};

// Was zu einer Kunst läuft: bei ihrem Wirken auf den Helden, an einem Ort, bei einem Schlag, solange ihre Fläche steht,
// solange ihr Geschoss fliegt.
struct ArtFxSpec {
    uint16_t first = 0, last = 0;  // Kennungen der Künste, einschließlich
    FxPair self, there, hit, zone, trail;
};

// Der erste Eintrag, der die Kunst deckt (besondere vor den allgemeinen), nullptr ohne.
const ArtFxSpec* art_fx_spec(int art);
// Zeichnet die Anzeige dieser Art für die Kunst die Teilchen? Dann lässt die Oberfläche ihre Punkte weg.
bool art_draws_fx(int art, game::ArtVisual::Kind kind);
// Die Zahl der Einträge der Tabelle (Prüfung).
size_t art_fx_table_size();
const ArtFxSpec* art_fx_table_at(size_t index);

class ArtEffects {
public:
    // Ereignisse und Daueranzeigen der Künste des Helden in Systeme; dt Sekunden seit dem letzten Aufruf.
    // Gibt die Zahl der neuen Systeme zurück.
    // others: Daueranzeigen der Helden anderer Spieler (coop/remote_forms.h).
    int update(Particles& particles, game::GameSession& session, double dt,
               const std::vector<game::ArtVisual>& others = {});
    // Ein Ereignis (Prüfung und Aufruf von update).
    int apply(Particles& particles, const game::ArtFx& e);
    void reset() { clock_ = 0; }

private:
    static int wave(Particles& particles, const std::vector<game::ArtVisual>& visuals, int floor);
    double clock_ = 0;
};

}  // namespace sacred::scene
