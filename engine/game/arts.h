#pragma once
// Kampfkünste und Zauber im Spiel (#3708, docs/module-combat.md "Kampfkünste im Spiel"): die rechte Maustaste führt
// die Kunst des gewählten Platzes aus, der Held geht in ihren Abstand, spielt ihre Bewegung, trifft oder zaubert zu
// den Zeitpunkten des Originals, und die Regeneration läuft wie dort (Zahlen in rules/art_tables.inc, Formeln in
// rules/arts.h). Ablauf nach OpenSacred docs/re/arts.md ("An art in a strike", "The arts' clips", "The Seraphim's",
// "The spells' executor", "The Seraphim's spells"; dort am Code der GOG-Exe 2.28 gelesen, hier übernommen, kein
// Code), Töne nach docs/re/sound.md "Spells and arts". Die Figur HeroArts gehört dem Kampf (game/combat.h) und
// benutzt dessen Treffer, Kreaturen und Ereignisse. Gelernte Künste, Stufen und Restzeiten stehen in
// HeroCharacter::arts() und damit im Spielstand, die Belegung der Plätze und alles Laufende auch (arts_save.cpp).
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <vector>

#include "game/coords.h"
#include "game/hero_inventory.h"
#include "gamedata/hero_template.h"
#include "model/math3d.h"
#include "rules/arts.h"
#include "rules/character.h"

namespace sacred::game {

class Combat;
class GameSession;
struct ArtsSave;
class HeroCharacter;
class SaveReader;
class SaveWriter;
struct Creature;
struct CreatureFight;
struct FightPose;
struct HeroBoost;

// Wie eine Kunst abläuft (0: noch nicht umgesetzt).
enum class ArtStyle : uint8_t {
    None,
    Hardhit,   // ein Schlag am Trefferzeitpunkt
    Flurry,    // ein Schlag je Trefferzeitpunkt der Bewegung (Attacke)
    Sweep,     // Rundum: je Takt die Kreatur an der Klinge, nie zweimal nacheinander
    Whirl,     // Wirbelschlag der Seraphim: Rundum mit Drehung und Rückstoß
    Kick,      // Tritt mit Rückstoß
    ClipOnly,  // nur die Bewegung (Tritt der Waldelfe und der allgemeine, 0x50AC00, 0x50CD10)
    Jump,      // Sprung aufs Ziel
    Blades,    // Schleuderklingen
    Boon,      // Waffe auf Zeit (1018, 1019)
    Spell,     // Zauber
    Shot,      // Schuss unter 1018 oder 1019 (kein Eintrag der Tabellen)
    Special    // Waffenkunst einer Klasse mit eigenem Ablauf (game/arts_<klasse>.cpp, run_special)
};
ArtStyle art_style(int id);
// The motion slot of a weapon art by the weapon's class, 0 where it plays an attack's motion.
int weapon_art_slot(int id, int weapon_class);
// The damage of a thrown thing alone, in place of the thrower's (0x56BC1A, 0x56ACD0).
void thrown_damage(rules::CombatBlock& b, const ItemValues& v);
// Die Kunst wirkt hier wie gelesen, nicht nur nach Vermutung (docs/module-combat.md).
bool art_assumed(int id);
// Bei Tag oder Nacht nicht zu machen (nur die Vampirin: Tagformen 1022 bis 1028 gerade, Nachtformen sonst, arts.md).
bool art_refused(int hero_class, uint16_t id, bool night);

// ---- Plätze der Leiste (HeroCharacter::art_bar) ----
// Zahl der Plätze: nach der Stufe (0x57F890), mit -cheat-arts fünf.
int art_slot_count(const HeroCharacter& hero);
// Behält belegte Plätze mit bekannten Künsten und füllt leere: erst Waffenkünste, dann Zauber (eigene Festlegung,
// das Original belegt sie über die Zauberseite).
void fill_art_bar(HeroCharacter& hero);
// Nächste bekannte Kunst auf diesen Platz (rechte Taste auf dem Platz, eigene Festlegung).
void cycle_art_slot(HeroCharacter& hero, int slot);
// Legt die gehaltene Kunst auf den Platz und wählt ihn (Kunstseite des Inventars, docs/re/interface.md "Input"); liegt
// sie schon auf einem anderen Platz, tauschen die beiden. Unbekannte Künste und Plätze ohne Wirkung (false).
// The key (0 to 5) on a learned art: binds it, the same key again frees it; an art has one key (0x580D00).
void bind_art_key(HeroCharacter& hero, int key, uint16_t id);
bool put_art_in_slot(HeroCharacter& hero, int slot, uint16_t id);
const HeroArt* find_art(const HeroCharacter& hero, uint16_t id);
// Textnummer des Namens (global.res), 0 unbekannt.
int art_name_text(int id);

// ---- Combos (arts_combos.cpp) ----
struct ComboStep {
    uint16_t art = 0;  // 0: no step
    uint16_t level = 0;
};
// The id of a combo on the bar (kComboId + index).
bool is_combo_slot(uint16_t id);
// 0x5813D0: sets one of the four combos; its wait starts anew. false without such a combo.
bool set_combo(HeroCharacter& hero, int index, const std::array<ComboStep, 4>& steps);

// Was die Darstellung von Effekten zeichnet, einfach gehalten.
struct ArtVisual {
    enum class Kind : uint8_t { Ring, Bolt, Burst };
    Kind kind = Kind::Burst;
    double x = 0, y = 0;  // Welteinheiten
    int floor = 0;
    double radius = 0;
    double height = 0;  // Standhöhe (Modelleinheiten), samt lift
    double lift = 0;    // über dem Boden
    uint32_t color = 0xffffffffu;
    double age = 0, life = 0.4;
    uint16_t art = 0;  // die Kunst, zu der es gehört (0 unbekannt): sie wählt in scene/art_fx die Wirkung
};

// Ein Ereignis für die Darstellung der Wirkungen (scene/art_fx.h, docs/module-game.md "Wirkungen der Künste"): was an
// einem Ort geschieht, einmal. Daueranzeigen (Flächen, Geschosse) stehen in visuals().
struct ArtFx {
    enum class Role : uint8_t {
        Self,   // die Kunst wirkt auf den Helden (Zauber auf sich, Beginn der Waffenkünste)
        There,  // an einem Ort (Zielpunkt, Einschlag, Landung)
        Hit     // ein Schlag oder Treffer auf eine Kreatur
    };
    uint16_t art = 0;
    Role role = Role::There;
    double x = 0, y = 0;  // Welteinheiten
    double height = 0;    // Standhöhe (Modelleinheiten)
    int floor = 0;
    double radius = 0;
    uint32_t color = 0xffffffffu;
};

// A shot of the Dwarf's gun arts for the picture (scene/gun_fx.h): the fire at the cannon's muzzle where he stands, the
// place where the mortar's shell strikes, the start of the flamethrower's stream, or a creature the cannon strikes.
struct GunShot {
    enum class Kind : uint8_t { Muzzle, Impact, Flame, Hit };
    Kind kind = Kind::Muzzle;
    double x = 0, y = 0;  // world units
    double height = 0;    // of the ground there (model units)
    int floor = 0;
    uint32_t creature = 0;              // of a Hit
    double toward_x = 0, toward_y = 0;  // the way of the shot through it (world units)
};

// How far the Vampiress is in a change of form.
struct FormClock {
    enum class Change : uint8_t { None, ToNight, ToDay, RanOut };
    Change change = Change::None;
    double t = 0, len = 0;  // seconds since it began, length of its motion
};

enum class ArtOrder : uint8_t {
    Started,     // die Kunst läuft
    Walking,     // der Held geht in ihren Abstand
    Recharging,  // noch nicht bereit (mit Ziel läuft er hin)
    NoTarget,    // braucht eine feindliche Kreatur oder einen begehbaren Punkt
    Locked,      // ihre Wirkung hält noch
    Busy,        // eine Kunst vor ihrer Tat
    Missing,     // noch nicht umgesetzt
    Refused      // geht hier nicht (tot, Stufe des Ziels, kein gerader Weg)
};
const char* art_order_name(ArtOrder o);

// Wie nah eine Kreatur an einem Punkt sein muss, um zu zählen (foes_within): der Mittelpunkt in den Halbmesser, oder
// schon ihr Körper (Halbmesser plus Trefferausdehnung des Typs).
enum class FoeReach : uint8_t { Center, Body };
// Gerufene Kreatur: Gefolge des Helden (hire) oder nur auf seiner Seite (Spinnen).
enum class SummonBond : uint8_t { Aside, Follower };
// Auftrag an HeroArts::queue_summon: Kreatur vom Typ type für die Kunst art, delay Sekunden später am Punkt (x, y)
// auf der Ebene floor, Stufe level, lebt life Sekunden (0: unbegrenzt). goal: Spinnen, die getroffene Kreatur.
struct SummonOrder {
    uint16_t art = 0;
    int type = 0;
    double x = 0, y = 0;
    int floor = 0;
    int level = 1;
    double life = 0;
    SummonBond bond = SummonBond::Follower;
    double delay = 0;
    uint32_t goal = 0;
};

// The weapon of 1013 on its way (arts_throw.cpp), for the interaction that keeps the ground items: first with the item,
// then, landed, with the place where it stays.
struct ThrownWeapon {
    uint32_t object = 0;  // WorldObject in the population
    InventoryItem item;
    double x = 0, y = 0;
    int floor = 0;
    bool landed = false;
};

// A sound that lasts as long as its effect, at the place where it is heard (OpenSacred docs/re/sound.md).
struct ArtLoop {
    uint16_t sound = 0;
    double x = 0, y = 0;
    int floor = 0;
};

class HeroArts {
public:
    HeroArts(Combat& combat, GameSession& session);

    // Rechte Maustaste: die Kunst des gewählten Platzes auf die Kreatur (0 keine) und den Punkt darunter.
    ArtOrder order(uint32_t target, double x, double y, int floor);
    ArtOrder make(uint16_t id, uint32_t target, double x, double y, int floor);
    bool combo_running() const { return combo_.run != 0; }
    // Alle umgesetzten Künste der Klasse auf Stufe 1, bereit (-cheat-arts zum Ausprobieren).
    void learn_all();
    bool ready(uint16_t id) const;

    // ---- Anschluss an den Kampf ----
    // Regeneration (auf dem Takt der Welt), Wirkungen, Flächen, Geschosse, Rückstöße.
    void tick(double dt, bool world_tick);
    // true, solange der Held mit einer Kunst beschäftigt ist; der Kampf tut dann selbst nichts.
    bool act(double dt, bool world_tick);
    // A click gives up an art the hero still walks to, and ends a running combo (arts_order.cpp).
    void cancel_order();
    // Tod des Helden, Spielstand: alles Laufende weg.
    void reset();
    // Everything that runs: the art, its effects, areas, shots and what they called (arts_save.cpp). load expects a
    // reset() before it; throws on data that does not parse.
    void save(SaveWriter& w) const;
    void load(SaveReader& r);
    bool busy() const { return action_.id != 0; }
    bool playing() const { return action_.id != 0 && !action_.approaching; }
    uint16_t current() const { return action_.id; }
    // The playing art holds the hero: a walk ordered now is lost (+0x200 bit 0x10).
    bool holds_hero() const;
    // Sprünge, 1018 und 1019: Schläge gehen am Helden vorbei (0x503AF9, Bit 0x10).
    bool spares_hero() const;
    bool holds_up() const { return action_.id == 1010 && !action_.acted && action_.aux[0] == 1; }
    FightPose pose() const;
    // Die Kreatur tut nichts (verwirrt, zurückgestoßen).
    bool holds(uint32_t creature_id) const;
    // Bekehrt (Wirkung 14): sie ist dem Helden nicht feind.
    bool converted(uint32_t creature_id) const;
    bool confused(uint32_t creature_id) const;
    // Lichtschild (Wirkung 0x19): lenkt er den Pfeil eines Schützen dieser Stufe ab? Würfelt nur, wenn er hält.
    bool turns_arrow(int shooter_level);
    // Zauberschutz (1046, effect 0x1A): does he turn aside a creature's spell of this caster level? Rolls only while
    // it holds; the turned spell's damage is shared among the foes about him.
    bool turns_spell(int caster_level, int damage);
    // Unter der Wasserform (Zauber 4) nimmt keine Kreatur den Helden zum Ziel.
    bool unseen() const;
    // Die Vampirin ist in der Nachtform (Klasse 7 oder Wirkung 22 von 1022); Nachtkünste gehen nur dann.
    bool night_form() const;
    // The change of form that runs or has just happened, for the other players (coop/remote_forms.h).
    FormClock form_clock() const;
    // Ein treffender Schlag des Helden: der Blutrausch der Nachtform (arts_night_form.cpp) erhöht den Schaden.
    int bloodlust_strike(int damage);
    void frenzy_strike();  // a landed strike of the Dwarf raises his frenzy (effect 47 of 1082)
    int greed() const;     // the Dwarf's 55: the value of each drop of his kills, 0 without the effect
    double bloodlust() const { return bloodlust_; }
    // Wutanfall des Zwergs (1082): Schadensfaktor 1 + p / 100 (1 - H / M), sonst 1.
    float berserk_factor() const;
    // Ruf des Todes des Dämons (Spruch 62): Schadensfaktor der Wirkung 46.
    float death_call_factor() const;
    // Wirkung 12 auf die Lebensregeneration.
    float health_regen_factor() const;
    // Unter 1018 (Ziel weiter als 200) oder 1019 ist der Angriff ein Schuss.
    bool shoots(double distance) const;
    // Gewöhnlicher Pfeil oder Bolzen in Richtung (tx, ty) (game::Combat, Fernkampf).
    void loose_arrow(double tx, double ty);
    void begin_shot(Creature& target);

    const std::vector<ArtVisual>& visuals() const { return visuals_; }
    // Ein Schlag einer Kreatur gegen eine Kreatur (damage nach dem Deckel durch das Leben des Ziels): die
    // Blutfledermaus (1035) gibt dem Helden die Hälfte zurück (0x56F9B0 nach OpenSacred "The bats").
    // The victim is what the strike hit: the distracting bat (595) turns it on itself (0x4E0183 and the AI's "foes
    // among the creatures", OpenSacred ai.md).
    void on_creature_strike(uint32_t attacker, uint32_t victim, int damage);
    // The guarding bats (596, 0x54E350) take what they can of a strike at her before the death test; what comes back
    // is the damage that still reaches her.
    int guard(int damage);
    // A raised dead has just killed this creature: the chain of 1034 (0x52F4CD).
    void raised_kill(uint32_t killer, uint32_t victim);
    // The sounds of the effects that hold now; the view keeps one voice per sound.
    std::vector<ArtLoop> loops() const;
    // Die Ereignisse seit dem letzten Aufruf (höchstens 128 liegen bereit, ältere fallen weg).
    std::vector<ArtFx> take_fx();
    // The gun shots since the last call.
    std::vector<GunShot> take_gun_shots();
    std::vector<ThrownWeapon> take_thrown();
    // Restzeit der Wirkung mit diesem Schlüssel am Helden, 0 keine.
    double effect_left(uint16_t key) const;
    // Radius of the light of art 20 around the hero, 0 without it (0x7850D0).
    int art_light() const;
    // Schläge, die die laufende oder letzte Kunst gegeben hat.
    int strikes() const { return strikes_; }
    // Restzeit, die eine Kreatur noch stillhält.
    double held_left(uint32_t creature_id) const;
    void stun(uint32_t id, double seconds) { held_[id].hold_until = now_ + seconds; }
    void queue_set_fireball(uint32_t id);
    void wound(uint32_t id, int damage, double seconds);
    // The type a creature changed by the Wood Elf's 36 really has (its kill pays by it), -1 if it is not changed.
    int32_t changed_from(uint32_t creature_id) const;
    // Die lebenden Kreaturen, die diese Kunst gerufen hat (Kennungen), für Darstellung und Tests.
    std::vector<uint32_t> summoned(uint16_t art) const;
    bool is_summoned(uint32_t creature_id) const;
    // Mehrspieler, Host: Wirkung der Kunst eines Spielers auf eine Kreatur (kind wie Combat::ArtEffect::Kind: 1
    // Rückstoß um amount Einheiten in Richtung (dx, dy), 2 Verwirrung und 3 Bekehrung für amount Sekunden). Geprüft hat
    // der Aufrufer.
    void apply_remote_effect(uint32_t creature_id, int kind, double amount, double dx, double dy);

private:
    friend class CreatureSpells;
    friend struct ArtsSave;  // arts_save.cpp walks the structs below
    struct Action {
        uint16_t id = 0;  // 0: keine
        ArtStyle style = ArtStyle::None;
        bool approaching = false;
        uint32_t target = 0;
        double px = 0, py = 0;  // Punkt der Order
        int level = 1;
        double distance = 0;  // Abstand, aus dem die Kunst beginnt
        double repath = 0;
        double sought_x = -1, sought_y = -1;  // where the target stood at the last order to walk to it, not saved
        double t = 0, len = 1.0, rate = 1.0;
        int slot = 0;  // Bewegungsplatz, 0 ein Angriffsschlag
        int weapon_class = 0;
        float points[8] = {};
        int n_points = 0, next_point = 0;
        bool acted = false, started_regen = false;
        uint32_t last_struck = 0;
        double face_x = 1, face_y = 0;
        double from_x = 0, from_y = 0, to_x = 0, to_y = 0;  // Sprung
        bool stepping = false;                              // walking backwards away from a target too close
        int after_act = 0;                                  // world ticks since the act
        double fly = -1;                                    // Sekunden im Flug, < 0 nicht
        double arc = 0;                                     // height of the jump's arc
        double aux[4] = {};                                 // Platz für die Sonderkünste der Klassen
        uint32_t aux_id = 0;
    };
    struct Effect {
        uint16_t key = 0;
        double until = 0;
        double from = 0;  // wirkt ab (Steinhaut, Glaubensstärke: 1,6 s nach der Tat)
        float attack = 0, defense = 0, resist[4] = {}, speed = 0;
        float arts_regen = 0, health_regen = 0;  // Anteile
        int level = 1;
        int bolts = 0;  // 16 (1018) oder 17 (1019)
        int deflect = 0;
        int spell_ward = 0;    // 1046: its level
        int arrows = 0;        // 1005: Pfeile je Schuss
        int strike_value = 0;  // Wirkung 18 (1016): ganzer Wert, den die Klinge je Sekunde auf einen Gegner gibt
        double next_strike = 0;
        uint32_t flags = 0;  // Marken der Sonderkünste der Klassen (arts_<klasse>.cpp)
        // Ruf des Todes (62): der Schadensfaktor steigt mit jedem Tod und fällt wieder.
        double kvalue = 1.0, klast = 0, kword = 0, kfall = 0;
        uint64_t kills0 = 0;
    };
    struct Held {
        double calm_until = 0, convert_until = 0, hold_until = 0;
        double confused_until = 0;         // art 18: walks and takes its foe, strikes nothing (0x4E0509)
        double slow_until = 0;             // the Mage's frost ring (effect 15), re-applied by the zone, not saved
        float slow = 1.0f;                 // its time factor
        double slide = 0, dx = 0, dy = 0;  // Rückstoß: Restweg und Richtung
        double z = 0, vz = 0;              // thrown by 1010: height above the ground and its speed
        // The Wood Elf's changeling (36, effect 20): until when it stands as an animal, and what it was.
        double changed_until = 0;
        bool flyer = false;            // thrown by the Dwarf's 1083: strikes what it meets on the way (0x44DFE0)
        std::vector<uint32_t> bowled;  // the creatures it has struck on this flight (one blow each)
        int32_t real_type = -1;
        uint32_t real_flags = 0;
    };
    struct Area {
        uint16_t key = 0;
        double x = 0, y = 0;
        int floor = 0;
        bool follows = false;
        double radius = 0, until = 0, next = 0;
        float damage[4] = {};
        bool only_undead = false;  // Creature.pak-Klassen 5, 9, 11 (Licht)
        // Bewegte Flächen der Klassen (arts_<klasse>.cpp): 2 sucht den nächsten Gegner, 3 kreist (Feuerspirale).
        int mode = 0, index = 0;
        double speed = 0, born = 0, cx = 0, cy = 0;
        uint32_t color = 0;  // 0: Farbe nach dem Schlüssel
        uint16_t cry = 0;    // Ton, einmal bei cry_at
        double cry_at = 0;
        bool once = false;  // verschwindet nach dem ersten Treffer (Pentagramm, Bombe)
        int sudden = 0;     // Gegner bis zu dieser Stufe sterben sofort (Pentagramm)
        double weaken = 0;  // Höllenfurcht: Wert der Wirkungen 1 und 2 (negativ) auf A und D der Gegner, kein Schaden
    };
    // Wirkungen 1 und 2 auf eine Kreatur (A und D mal (Faktor + Wert) / Faktor), solange sie halten; a0, d0 die Werte
    // davor, a1, d1 die gesetzten (nur was noch so steht, wird zurückgesetzt, ein neuer Block bleibt).
    struct Weak {
        uint16_t key = 0;
        double until = 0;
        float a0 = 0, d0 = 0, a1 = 0, d1 = 0;
    };
    struct Bolt {
        double x = 0, y = 0, dx = 0, dy = 0, speed = 0, until = 0;
        int floor = 0;
        float damage[4] = {};
        bool pierces = false, spent = false;
        uint16_t hit_sound = 0;
        uint32_t color = 0xffffffffu;
        // Geschosse, die weiterfliegen und jede Sekunde wieder treffen (Wirbelwind, Eissplitter): Takt, Reichweite,
        // Rückstoß (nur Ziele unter 5 L + 0,4 Heldenstufe).
        double rehit = 0, next = 0, radius = 0, knock = 0;
        int level = 1;
        // Pfeile der Waldelfe: Schlag mit Faktor statt Zaubertreffer, Lenkpfeil (home: Ziel, Wendung je Sekunde).
        float strike_factor = 0;
        uint32_t home = 0;
        uint16_t art = 0;    // die Kunst, die es schoss
        bool plain = false;  // gewöhnlicher Schuss: der Schlag der Waffe am ersten Treffer
        bool through_ghosts = false;
    };
    // Verzögerte Taten der Klassen (Phasen: der Held steht nach 2,8 s am Ziel).
    struct Later {
        double at = 0;
        // 1 Held versetzen, 2 Seele heilt (goal: the corpse), 3 Falle landet (type, goal: x and y of the throw),
        // 4 Zwerg, 5 Kreatur rufen, 6 the next leap of the chain lightning (goal: the creature just struck, type:
        // strikes left), 7 a late sound (arg)
        int kind = 0;
        double x = 0, y = 0;
        int floor = 0;
        int arg = 0;  // Stufe
        int key = 0;  // Kunst
        // Gerufene Kreaturen (kind 5, arts_summons.cpp): Typ, Lebenszeit, Gefolge, Ziel (0 keins).
        int type = 0;
        double life = 0;
        bool follower = false;
        uint32_t goal = 0;
    };
    // Eine Kreatur, die eine Kunst gerufen hat (Spinnen, Einhorn, Wolf, Fledermäuse, Erweckte); sie kämpft für den
    // Helden. Nicht im Spielstand.
    struct Summon {
        uint32_t id = 0;
        uint16_t art = 0;
        double until = 0;  // 0: lebt, bis sie stirbt
        bool follower = false;
        uint32_t goal = 0;  // Spinnen: die getroffene Kreatur, auf die sie zuerst gehen
    };
    // Brand, Gift und andere Wirkungen auf Kreaturen, je Sekunde ein sicherer Treffer.
    struct Dot {
        uint32_t id = 0;
        double until = 0, next = 0;
        float damage[4] = {};
    };
    // Zonen der Zauber (Bannkreis): wer hinein läuft, läuft hinaus.
    struct Zone {
        double x = 0, y = 0, radius = 0, until = 0;
        int floor = 0, level = 1, kind = 0;  // 2 Bannkreis, 3 Frostring, 64 Höllenfeuer
        double next = 0;
        float damage[4] = {};
    };

    struct ComboRun {
        int run = 0;    // index + 1 (+0x2B4)
        int step = 0;   // the next step (+0x2B3)
        int mark = 0;   // +0x401: the arts' uses go to the combos until the hero is idle
        int level = 0;  // of the step being given, else 0
        uint32_t target = 0;
        double x = 0, y = 0;  // the point of the order
        int floor = 0;
    };

    // Starts the ready combo of the order. While it runs, art orders are dropped (Busy) and a click that walks or
    // strikes ends it (cancel_order).
    ArtOrder run_combo(const ComboRun& order);
    ArtOrder next_combo_step();
    bool retarget_combo(uint16_t id, double& x, double& y);
    uint32_t next_combo_foe(bool jump);
    void end_combo();
    void tick_combos();
    void regenerate_combos(double dt);
    void use_combos(double seconds);
    HeroCharacter& hero() const;
    int level_of(const HeroArt& a) const;
    HeroArt* entry(uint16_t id);
    void update_times();
    void regenerate(float dt);
    void start_regen();
    // at_order: made where the order found the hero, so the class may cry (arts_cry.cpp).
    void begin(bool at_order);
    void finish();
    void run(double dt, bool world_tick);
    // The styles of run() that need more than a few lines.
    void run_flurry(double u, float factor);
    uint32_t flurry_foe(double x, double y) const;
    void run_kick(double u, float factor, const rules::WeaponArtRecord& w);
    bool run_jump(double u, float factor, const rules::WeaponArtRecord& w);
    void take_off();
    void run_blades(double u, float factor, bool end);
    void run_boon(double u, const rules::WeaponArtRecord& w);
    void fire_shot();
    void cast();
    // ---- The way to the art's distance (arts_order.cpp, 0x4FD0F0) ----
    // Started: the hero stands right and begins. Walking: on the way. Refused: no way.
    ArtOrder approach(const Creature& t);
    void walk_to_action(double dt);
    // When the step back looks for its point: 16 directions at the order, 8 on the way.
    enum class StepBack : uint8_t { AtOrder, OnTheWay };
    // A point the step back can end on: the art's distance from the target, seen from the hero.
    std::optional<CellPos> step_back_point(const Creature& t, StepBack when) const;
    bool start_step_back(const Creature& t, StepBack when);
    // A walk ordered while the art plays ends it, unless the art holds the hero (0x52EE6B); true: it ended.
    bool cut_by_walk();
    // A click on a foe after the act ends the art, the plain attack follows.
    void take_click(bool world_tick);
    // ---- Cries (arts_cry.cpp) ----
    void cry(bool at_order);
    bool alive(uint32_t id) const;
    // Angreifbare lebende Kreaturen auf der Ebene des Helden, nah bei (x, y), nach Entfernung.
    // Where the thrown blade of 1054 is now and how close a body has to be; false with empty hands.
    bool blade_at(double& x, double& y, double& radius) const;
    // Where the weapon bone of one hand is in the running motion; empty without a model.
    std::optional<Vec3> weapon_bone(bool left) const;
    std::optional<Vec3> weapon_point(bool left) const;
    std::optional<Vec3> sweep_point(int hand) const;  // the point of the blade in that hand (0x504F37)
    Vec3 beside_hero(const Vec3& bone) const;         // a bone of her body as a place in the world
    // ---- The thrown weapon of 1013 (arts_throw.cpp) ----
    struct Flight1013 {
        uint32_t object = 0;  // 0: nothing flies
        int32_t type = 0;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0, t = 0, len = 0;
        int floor = 0, level = 1;
        float factor = 1;
        rules::CombatBlock block;  // the hero at the throw, with the damage of the thrown weapon alone
    };
    int throw_slot() const;  // the hand whose weapon flies, -1 none
    void throw_weapon(float factor);
    void tick_throw(double dt);
    // The parts of tick() after the specials: held creatures, areas, bolts and what is shown of them.
    void tick_held(double dt, bool world_tick);
    void move_held(uint32_t id, Creature& cr, Held& held, double dt);
    void tick_turned(uint32_t id, const Creature& cr, Held& held, bool world_tick);
    void turned_attack(uint32_t turned, const Creature& cr);
    void tick_areas();
    void strike_area(Area& a);
    bool area_hits(const Area& a, uint32_t id);
    void fly_bolt(Bolt& b, double dt);
    void bolt_hits(Bolt& b, const std::vector<uint32_t>& found);
    void update_visuals(double dt);
    void add_glow_ball(const Area& a);
    void thrown_strike(uint32_t id);
    void land_throw(double x, double y);
    std::vector<uint32_t> foes_within(double x, double y, double radius, FoeReach reach) const;
    // Sure: the hero's ordinary strike with no art in it, landing without the roll of a hit (the flyer's blows).
    enum class StrikeRoll : uint8_t { Rolled, Sure };
    bool strike(uint32_t id, float factor, StrikeRoll roll = StrikeRoll::Rolled);
    void bowl_over(uint32_t flyer, double heading_x, double heading_y);
    void sure_strike(uint32_t id, const float (&damage)[4], bool periodic = false);
    void spell_damage(int spell, int level, float (&damage)[4]) const;
    void knock(uint32_t id, double distance, double chance_level, bool scaled, double hold = 3.0);
    void sweep(double angle, double reach_percent, bool knocks);
    void shoot_art_arrow(const Action& a, float factor);
    void hang_at_hand();  // 1010: the target's neck in the Gladiator's right hand
    int multi_shot() const;
    void restore_changed(Creature& cr, Held& held) const;
    void shoot_bow_arrows(const Action& a, int kind, int n, float factor);
    bool gun_art(int id) const;  // the Dwarf's 1078 to 1080 with a gun
    void run_gun(double u, float factor);
    void gather_gun_targets();
    bool bow_art(int id) const;  // the Seraphim's 1069 to 1071 and the Wood Elf's 1061 to 1063 with a bow or crossbow
    void shoot_bow_art(const Action& a);
    void shoot_bow_ray(double tx, double ty, uint32_t target, float factor);
    void shoot_bolt(double tx, double ty, double speed, double life, const float (&damage)[4], bool pierces,
                    uint32_t color, uint16_t hit_sound);
    void add_effect(const Effect& e);
    void apply_boost();
    // ---- Sonderkünste der Klassen (arts_classes.cpp verteilt, je Klasse eine Datei arts_<klasse>.cpp) ----
    // Darf die Kunst auf dieses Ziel gemacht werden (Klassen, Größen, Waffen)? t kann leer sein.
    ArtOrder may_make_special(uint16_t id, const Creature* t) const;
    // Ein Bild einer Sonderkunst am Takt der Welt oder am Ende der Bewegung (u: Anteil der Bewegung).
    void run_special(double u, bool end);
    // Wirkung eines Zaubers der Klassen; false, wenn der Zauber keiner davon ist.
    bool cast_special();
    // Wirkungen mit eigenem Takt (Klingenblick), Bewegung der Sonderflächen.
    void tick_special(double dt, bool world_tick);
    // Tempo und Bewegungsplatz mancher Sonderkünste hängen von Weite und Modell ab.
    float special_rate(float factor) const;
    int special_slot(int slot) const;
    // Wurf des Rückstoßes oder Haltens (0x4FC9D0): Chance 100 * 5 L / M Prozent, Boss * 0,769, große Typen * 0,833.
    bool kick_roll(uint32_t id, double chance_level);
    // Lenkpfeil: nächstes Ziel nach einem Treffer, die nächste Kreatur beim getroffenen im Umkreis 316.
    uint32_t next_home(uint32_t struck, uint32_t current);
    bool run_vampiress(double u, bool end);
    void call_wolf(int level);
    void call_bat(const rules::WeaponArtRecord& w, int level);
    void storm(const rules::WeaponArtRecord& w, int level);
    void master_bite(const rules::WeaponArtRecord& w, int level, Creature& t, CreatureFight& f);
    void claw_leap(const Creature& t);
    void claw_land(const rules::WeaponArtRecord& w, int level);
    ArtOrder may_make_vampiress(uint16_t id, const Creature* t) const;
    // ---- Nachtform der Vampirin (arts_night_form.cpp): Wirkung 22, hier unter dem Schlüssel 1022 ----
    static constexpr uint16_t kNightForm = 1022;
    Effect* effect_of_night();
    void enter_night_form(int level, double seconds);
    void leave_night_form();
    void night_form_ran_out();
    void add_own_comets();
    void reset_day_waits();
    bool sun_shines() const;
    float sun_burn_factor() const;
    void burn_in_the_sun();
    void tick_vampiress(double dt);
    // The skull of 1033 (arts_vampiress.cpp).
    void send_skull(uint32_t target, int level);
    void distract(uint32_t victim, uint32_t bat);
    void tick_skulls(double dt);
    void touch_skull(Bolt& b, const std::vector<uint32_t>& found);
    // The Mage's bolts that jump (33) and the gust's disarming (arts_mage.cpp).
    bool chain_reaches(double x, double y, const Creature& t, int floor);
    // leap: from x, y at level arg, with type strikes left, this one counted.
    void chain_strike(uint32_t id, const Later& leap);
    void disarm_roll(uint32_t id, int level);
    // The trap ball in the air (arts_dark_elf.cpp).
    void add_trap_balls();
    void tick_souls();
    bool run_daemon(double u, bool end);
    // ---- Flight of the Daemon (arts_flight.cpp): the effect of art 1094 ----
    static constexpr uint16_t kFlight = 1094;
    Effect* effect_of_flight();
    // Over a cell that only the flight carries her across.
    bool over_the_void() const;
    bool on_building_cell() const;
    void start_flight();
    void end_flight();
    void tick_flight();
    bool land();
    void strain();
    void count_down(const Effect& e);
    ArtOrder may_make_daemon(uint16_t id, const Creature* t) const;
    bool cast_daemon();
    void tick_daemon(double dt);
    void lay_fire_lines();
    static void apply_daemon_boost(HeroBoost& b, const Effect& e);
    void touch_breath(const Bolt& b, const std::vector<uint32_t>& found);
    bool is_burning(uint32_t id) const;
    // Senkt A und D einer Kreatur um den Wert (negativ, Anteil) für seconds; false, wenn sie schon eine Wirkung dieser
    // Kunst trägt oder nicht gefunden wird.
    bool weaken(uint32_t id, uint16_t key, double value, double seconds);
    void release_weak(bool all);
    bool run_dwarf(double u, bool end);
    ArtOrder may_make_dwarf(uint16_t id, const Creature* t) const;
    bool cast_dwarf();
    void tick_dwarf();
    void area_over(const Area& a);
    void add_dot(uint32_t id, double seconds, const float (&damage)[4]);
    bool run_wood_elf(double u, bool end);
    ArtOrder may_make_wood_elf(uint16_t id, const Creature* t) const;
    bool cast_wood_elf();
    void tick_wood_elf(double dt);
    // ---- Gerufene Kreaturen (arts_summons.cpp) ----
    // Ruft nach order.delay Sekunden eine Kreatur für die Kunst (false: der Typ fehlt in Creature.pak, nie gerufen).
    bool queue_summon(const SummonOrder& order);
    uint32_t make_summon(const Later& l);
    int spiders(uint32_t target, int level);
    // Erweckung 1034: die Leiche steht als Gefolge auf (Stufe level, lebt seconds); false, wenn es keine Leiche ist.
    bool raise_dead(uint32_t id, int level, double seconds);
    // Stufe einer gerufenen Fledermaus: die größere von Heldenstufe und Mitte der Stufen des Sektors (hire, 0x54CFFB).
    int bat_level() const;
    // Die nächste Leiche bis radius um den Punkt (Erweckung), 0 keine.
    uint32_t corpse_near(double x, double y, double radius) const;
    // Tötet die Kreaturen dieser Kunst (Leben 0, 0x549480), bis keep übrig sind (die ältesten zuerst).
    void end_summons(uint16_t art, int keep);
    int summon_count(uint16_t art) const;
    void tick_summons();
    void start_due_summons();
    void tend_summons();
    uint32_t summon_foe(const Summon& s) const;
    bool run_dark_elf(double u, bool end);
    ArtOrder may_make_dark_elf(uint16_t id, const Creature* t) const;
    void tick_dark_elf();
    void land_trap(int id, int level, double x, double y, int floor);
    bool run_gladiator(double u, bool end);
    bool cast_mage();
    ArtOrder may_make_mage(uint16_t id, const Creature* t) const;
    void tick_mage(double dt);
    ArtOrder may_make_gladiator(uint16_t id, const Creature* t) const;
    void tick_gladiator();
    void sound(uint16_t id, double x, double y, int floor);
    void burst(double x, double y, int floor, uint32_t color, double radius = 40, double life = 0.4);
    // Ereignis für die Darstellung; art 0 nimmt die laufende Kunst (oder die der Fläche oder des Geschosses, das gerade
    // trifft, fx_art_).
    GunShot& gun_shot(GunShot::Kind kind, double x, double y, int floor);
    void fx(ArtFx::Role role, double x, double y, int floor, double radius, uint32_t color, uint16_t art = 0);
    uint16_t fx_art() const { return fx_art_ ? fx_art_ : action_.id; }

    Combat& c_;
    GameSession& s_;
    Action action_;
    ComboRun combo_;
    double bloodlust_ = 0;  // Blutrausch der Vampirin (+0x584)
    double frenzy_ = 0;     // the Dwarf's frenzy of 1082 (+0x584 too): points on his attack speed
    int frenzy_given_ = 0;  // what apply_boost laid on the attack speed
    const Effect* berserk_effect() const;
    void tick_frenzy(double dt);
    struct Flight {
        CellPos cell;   // the cell she was over at the last tick
        int count = 0;  // last second shown above her head
        int drain = 0;  // health per half second once the flight is overdue, 0 before
        double next_drain = 0;
    };
    Flight flight_;
    Flight1013 flying_;
    std::vector<ThrownWeapon> thrown_;
    std::vector<Effect> effects_;
    std::map<uint32_t, Held> held_;
    std::vector<Area> areas_;
    std::vector<Bolt> bolts_;
    std::vector<Later> later_;
    std::vector<Summon> summons_;
    std::map<uint32_t, Weak> weak_;
    std::vector<uint32_t> set_fireballs_;
    std::vector<Dot> dots_;
    std::vector<uint32_t> kills_seen_;  // Tentakel: Kreaturen, deren Tod schon ein Tentakel aufrichtete
    std::vector<uint32_t> souls_seen_;  // Seelenfänger: Kreaturen, deren Tod schon eine Seele schickte
    std::vector<Zone> zones_;
    std::vector<ArtVisual> visuals_;
    std::vector<ArtFx> fx_;
    std::vector<GunShot> gun_shots_;
    double ran_out_at_ = -1e9;  // when the time of the night form was over
    uint16_t fx_art_ = 0;       // gesetzt, solange eine Fläche oder ein Geschoss trifft (Takt), sonst 0
    double now_ = 0;
    int strikes_ = 0;
    std::minstd_rand cry_dice_{1};  // cries are only heard: they must not move the fight's dice
};

}  // namespace sacred::game
