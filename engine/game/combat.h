#pragma once
// Kampf im Spiel (Meilenstein 7 und 8, docs/module-combat.md): der Held greift per Linksklick eine Kreatur an,
// feindliche Kreaturen bemerken ihn, kommen heran und schlagen zu, Treffer über rules::resolve_strike, Treffer- und
// Todesbewegung, Leichen, Erfahrung und Stufenaufstieg (rules::kill_experience), Beute (rules::roll_drops, legt
// das Paket interact über take_drops() auf den Boden), Regeneration (rules::RegenAccumulator), Tod und Rückkehr
// des Helden. Leben, Erfahrung, Stufe, Kampfwerte und Gold des Helden führt game::HeroCharacter (Paket hud,
// GameSession::character()); der Kampf liest und schreibt nur dort. Ohne Windows-Header, ohne Renderer;
// deterministisch bei gleichem Startwert und gleichen Befehlen (eigener rules::Random). Gezeichnet wird in
// engine/scene (Bewegung über pose()), Töne und Schadenszahlen spielt die Sitzung in app/ über take_events() und
// numbers().
//
// Nach OpenSacred docs/re/fight.md, ai.md, motions.md, sound.md, items.md, inventory.md (dort am Code der GOG-Exe
// 2.28 gelesen oder im Original gemessen; hier übernommen, nicht selbst geprüft, kein Code übernommen). Die
// Adressen und Zahlen stehen an den Konstanten in combat.cpp, belegt und vermutet in docs/module-combat.md.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/coords.h"
#include "model/math3d.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/loot.h"
#include "rules/random.h"
#include "rules/second_life.h"

namespace sacred {
class ModelPak;
}

namespace sacred::game {

class GameSession;
class CreatureSpells;
class HeroArts;
struct Creature;
struct View;

// Bewegungen, die der Kampf von einem Modell braucht (Plätze nach motions.md "The slots of the actions").
// Run: Laufbewegung (nur für die Fußzeitpunkte der Schritte). Slot: ein Bewegungsplatz als Variante (Kampfkünste).
enum class FightMotion : uint8_t { Stance, Attack, Hit, Death, Run, Walk, Slot };

// Dauer und Zeitpunkte einer Bewegung: Dauer in Sekunden der Bewegung (letzte Schlüsselzeit), Trefferzeitpunkt
// als Anteil (MOTIONS.PAK +0x66 = MotionDesc +0xA0, 0 heißt 0,5), Eigenfaktor (+0x62 = MotionDesc +0x9C),
// Fußzeitpunkte der Gang- und Laufbewegung (+0x46 = MotionDesc +0x80, [1] rechts, [0] links).
struct MotionTiming {
    bool valid = false;
    double duration = 1.0;
    float hit = 0.5f;
    float hit2 = 0;  // zweiter Trefferzeitpunkt (MotionDesc +0xA4), 0 keiner
    float speed = 1.0f;
    float feet[2] = {0, 0.5f};
    int variants = 1;  // Angriff: belegte Plätze ab 79 + 5c am Stück, höchstens fünf (0x546B22..0x546B5B)
    // Alle Trefferzeitpunkte bis zum ersten ohne Wert (MotionDesc +0xA0..+0xBC), für die Attacke der Künste.
    float points[8] = {};
    int n_points = 0;
};
// Abfrage für Kreaturtyp (Items.pak-Platz des Modells), Bewegung, Waffenklasse und Variante (Tod: Platz 173,
// 174 oder 228; Angriff: 0 bis 4 ab dem ersten Platz der Klasse). Ohne Abfrage gelten feste Vorgaben (vermutet: Angriff
// 1 s mit Treffer bei 0,5, Tod 1,5 s).
using MotionLookup = std::function<MotionTiming(int32_t type, FightMotion kind, int weapon_class, int variant)>;

// Where a bone of the creature type's body is, seconds into the motion of a slot (model frame: x ahead, z up).
// With `item` the bone of that weapon as the body holds it in the hand slot (12 left, 13 right). Empty without model,
// motion or bone.
using BoneLookup = std::function<std::optional<Vec3>(int32_t type, int slot, const char* bone, double seconds,
                                                     uint32_t item, int hand)>;

// Was die Darstellung für eine Figur spielt.
struct FightPose {
    // Art: Bewegung einer Kampfkunst, variant ist ihr Platz (0 ein Angriffsschlag).
    enum class Action : uint8_t { None, Stance, Attack, Hit, Dying, Dead, Art } action = Action::None;
    double time = 0;       // Zeit in der Bewegung (schon mit Tempo), Tod: auf das Ende gehalten
    int weapon_class = 0;  // Klasse dessen, was die Figur hält (0x546F80): Plätze 14 + c, 79 + 5c
    int variant = 0;       // Tod: Platz 173, 174 oder 228; Angriff: 0 bis 4
};

// Ereignis für Töne und Anzeige; die Sitzung holt sie je Bild mit take_events().
struct CombatEvent {
    enum class Kind : uint8_t {
        Swing,       // Schlag beginnt (Stimme ATTACK, nur ohne Kette)
        Woosh,       // Schlag in Reichweite (Waffe WOOSH)
        Hit,         // Treffer mit Schaden (Waffe HIT, Stimme des Getroffenen NORMALHIT oder CRITICALHIT)
        Parade,      // kein Schaden (Waffe PARADE)
        Death,       // Kreatur stirbt (Stimme DEATH)
        HeroDeath,   // der Held stirbt
        Respawn,     // der Held steht wieder auf
        LevelUp,     // Stufenaufstieg (amount = neue Stufe)
        Experience,  // Erfahrung für eine Tötung (amount)
        Loot,        // Gegenstand fällt (amount = Platz in drops())
        Footstep,    // Schritt des Helden
        Art,         // Ton einer Kampfkunst (sound), amount = Kunst
        Cry          // battle cry of the hero (sound), amount = art; one at a time
    };
    Kind kind = Kind::Hit;
    uint32_t actor = 0;   // Kreatur, 0 = Held
    uint32_t target = 0;  // Kreatur, 0 = Held
    int amount = 0;
    double x = 0, y = 0;  // Ort des Tons (Welteinheiten)
    int floor = 0;
    uint32_t profile = 0;  // Tonprofil (sndProfiles.pak), 0 ohne Ton
    int group = -1;        // Gruppe 0..7 des Profils
    uint16_t sound = 0;    // feste Kennung in sound.pak statt eines Profils
};

// Schadenszahl über dem Kopf (fight.md "A strike's resolution", im Original gesehen): gelb, was der Held anrichtet,
// rot, was er nimmt; etwa 0,7 s voll, steigt etwa 30 Pixel je Sekunde bei Zoom 1, nach 1,5 bis 2,2 s weg.
struct DamageNumber {
    double x = 0, y = 0;  // Welteinheiten des Getroffenen
    double height = 0;    // Standhöhe (Modelleinheiten)
    int floor = 0;
    int value = 0;
    bool by_hero = true;
    uint32_t color = 0;  // 0xFFRRGGBB instead of the two colours above, 0: none
    double age = 0;
    static constexpr double kFull = 0.7, kLife = 1.8, kRise = 30.0;
};

// What a caster is about (game/creature_spells.h).
struct CasterState {
    int spell = 0;        // of the running cast (phase Strike), 0 a strike by hand
    double x = 0, y = 0;  // the point of the order
    int floor = 0;
    uint32_t aid = 0;    // the friend of a heal
    double ready = 0;    // +0x24D: no cast before (game::CreatureSpells time)
    int stand = 0;       // decisions it still stands
    int moves = 0;       // walks into the band since the last cast
    bool after = false;  // the first decision after a cast
    // The weapon arts (game/creature_arts.cpp).
    int mark = 0;    // CreatureSpells::Mark: what the type's mark +0x25F became in this fight
    int slot = 0;    // motion slot of the running art, kPlainClip an attack's, 0 the spell's own
    int blows = 0;   // strikes the running art has done
    int volley = 0;  // throws still to come
    int wanted = 0;  // the art it comes up to its target for
};

// Undead that stand up once after their first death (rules/second_life.h).
enum class SecondLife : uint8_t { Unused, Pending, Used };

// Zustand einer Kreatur im Kampf.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): fields grouped by meaning, a few hundred at most.
struct CreatureFight {
    enum class Phase : uint8_t { Idle, Engaged, Strike, Flee, Dying, Dead };
    uint32_t id = 0;
    int level = 1;
    rules::CombatBlock block;
    int health = 0;
    Phase phase = Phase::Idle;
    double phase_time = 0;     // Sekunden seit Beginn der Phase
    double strike_len = 1.0;   // Dauer des Schlags in Sekunden (Bewegung durch Tempo)
    double strike_rate = 1.0;  // Tempo der Schlagbewegung
    double hit_at = 0.5;       // Sekunden bis zum Treffer
    bool hit_done = false;
    bool chained = false;  // Kettenschlag (ohne Stimme ATTACK)
    bool pause = false;    // nach einem Schlag ohne Kette ein Takt ohne Entscheidung (nicht im Spielstand)
    double hit_clip = -1;  // Trefferbewegung seit (Sekunden), < 0 keine
    int death_slot = 174;
    double death_len = 1.5;           // Dauer der Todesbewegung (Sekunden)
    bool fled = false;                // einmal je Kampf geflohen
    bool attackable = false;          // feindlich mit Creature.pak-Satz
    bool hostile = false;             // greift selbst an
    double order_x = 0, order_y = 0;  // letztes Laufziel
    double ring = 0;                  // Lebensring sichtbar bis (Spielzeit)
    rules::RegenAccumulator regen;
    uint32_t voice = 0;  // Tonprofil der Stimme (0 keins)
    bool split = false, swoop = false;
    int size = 130;       // Größe des Typs für die Reichweite (0x4DBC60)
    uint32_t target = 0;  // Gegner dieser Kreatur: 0 der Held, sonst eine Kreatur (Attack 92); Spielstand CTGT
    CasterState cast;
    // Raised by spell 43: its next death gives no experience.
    bool raised = false;
    SecondLife second_life = SecondLife::Unused;  // Pending: lies there and will rise; saved as RISE
};

// Ein Gegenstand, den eine Kreatur beim Tod fallen lässt; das Paket interact legt ihn als Bodengegenstand ab
// (Interaction::drop_loot, docs/module-combat.md "Beute").
struct LootDrop {
    rules::DropItem item;
    double x = 0, y = 0;  // Ort der Leiche (Welteinheiten)
    int floor = 0;
    uint32_t from_creature = 0;
    double time = 0;  // Spielzeit des Todes
};

// Der Held im Kampf (Ablauf). Seine Werte (Leben, Erfahrung, Stufe, Kampfwerte, Gold) stehen in HeroCharacter.
struct HeroFight {
    enum class Phase : uint8_t { Idle, Approach, Strike, Dying, Dead };
    uint32_t weapon_type = 0;       // Typ in der rechten (sonst linken) Hand, 0 unbewaffnet
    int weapon_class = 0;           // Waffenart (Weapon.pak +0x1E), 14 zählt als 12; Nachtform 0 (0x5467C9)
    int gun_kind = 0;               // 13 a pistol, 14 a musket in the hand (the Dwarf's guns), else 0
    uint32_t weapon_profile = 502;  // Items.pak +0x24 der Waffe, Fäuste 502
    uint32_t voice = 0;             // Heldenstimme (1008 Seraphim ...)
    Phase phase = Phase::Idle;
    double phase_time = 0;
    uint32_t target = 0;      // angegriffene Kreatur
    bool held = false;        // Taste gehalten: weiter zuschlagen
    bool until_dead = false;  // Testskript: zuschlagen, bis das Ziel tot ist
    int strikes_left = 0;     // Schläge, die ein Klick noch gibt
    double strike_len = 1.0, strike_rate = 1.0, hit_at = 0.5, second_hit_at = -1;
    int hits_done = 0;
    int attack_variant = 0;  // Bewegung des laufenden Schlags; nur Darstellung, darum nicht im Spielstand
    double repath = 0;       // nächste Neuberechnung des Wegs zum Ziel
    double hit_clip = -1;
    int death_slot = 174;
    double death_len = 1.5;
    double fight_until = 0;  // Kampfhaltung bis (Spielzeit): Regeneration RegInFight
    rules::RegenAccumulator regen;
    rules::KnockdownState knockdown;
    double step_phase = 0;  // Lage in der Laufbewegung für die Schritte
    // Fernkampf und Strg+Klick (nicht im Spielstand: ein Schuss dauert unter einer Sekunde).
    bool come_on = false;                 // Ziel war außer Schussweite oder Sicht: näher heran
    double sought_x = -1, sought_y = -1;  // where the target stood at the last order to walk to it
    double aim_x = 0, aim_y = 0;          // Schlag ohne Ziel (Strg+Klick auf den Boden)
    double ring = 0;                      // Lebensring sichtbar bis (Spielzeit)
    int deaths = 0;
    double survived = 0;  // seconds in combat stance since the last death (survival bonus, 0x424A60)
    int survival_minutes() const { return int(survived / 60.0); }
};

struct CombatStats {
    uint64_t hero_strikes = 0, hero_hits = 0, creature_strikes = 0, creature_hits = 0;
    uint64_t kills = 0, drops = 0, hero_deaths = 0, engagements = 0, flights = 0, level_ups = 0;
    int64_t damage_dealt = 0, damage_taken = 0;
};

// Zustand des Kampfs für Spielstände (game/savegame.h): Ablauf des Helden, Kampfzustand jeder Kreatur (nach Kennung
// geordnet), Zähler, Zufall und Takte. Ereignisse, Schadenszahlen und noch nicht abgeholte Beute gehören nicht dazu.
struct CombatSnapshot {
    HeroFight hero;
    std::vector<CreatureFight> fights;
    CombatStats stats;
    uint32_t random_state = 1;
    double time = 0, tick_acc = 0, look_acc = 0;
    CellPos home;
};

class Combat {
public:
    // Nach GameSession::character() anlegen (Ladeschritt 3).
    Combat(GameSession& s, uint32_t seed = 1);
    ~Combat();
    // Kampfkünste und Zauber des Helden (game/arts.h).
    HeroArts& arts() { return *arts_; }
    const HeroArts& arts() const { return *arts_; }
    // The spells of the creatures (game/creature_spells.h).
    CreatureSpells& spells() { return *spells_; }

    void set_motion_lookup(MotionLookup f) { motions_ = std::move(f); }
    void set_bone_lookup(BoneLookup f) { bones_ = std::move(f); }

    // Ein Bild: Phasen, Bewegungsfolge, alle 0,1 s Entscheidungen der Kreaturen und Regeneration. Nach der KI.
    void update(double dt);

    // ---- Schnittstelle zum Linksklick (geteilt mit dem Paket interact, docs/module-combat.md) -----------------
    // Kreatur unter dem Bildpunkt, die der Held angreifen darf (feindlich, lebend), 0 wenn keine.
    uint32_t enemy_at(const View& v, double sx, double sy);
    // Darf der Held die Kreatur angreifen (feindlich mit Creature.pak-Satz, lebend)?
    bool attackable(uint32_t creature_id);
    // Angriff: der Held läuft hin und schlägt einmal zu; solange set_held(true), schlägt er weiter.
    bool attack(uint32_t creature_id);
    void set_held(bool held) { hero_.held = held; }
    // Testskript: zuschlagen, bis das Ziel tot ist.
    bool attack_until_dead(uint32_t creature_id);
    // Strg+Klick: von der Stelle aus zuschlagen oder schießen (fight.md "The hero's attack", 0x52EE90), auf die
    // Kreatur oder in Richtung des Punkts (creature_id 0).
    bool attack_here(double x, double y, uint32_t creature_id);
    // Bogen, Armbrust oder Schusswaffe in der Hand.
    // Der Schusston des Helden: Gruppe 3 (SHOOT) des Waffenprofils (0x4DF047).
    void shot_sound();
    // Creature type the hero has right now: 7 while the Vampiress's night form lasts (0x557040), else her class.
    int32_t hero_type() const;
    bool hero_ranged() const { return hero_.weapon_class == 7 || hero_.weapon_class >= 12; }

    // ---- Lebensringe (fight.md "The health rings", 0x599910) -------------------------------------------------
    struct HealthRing {
        uint32_t alpha = 0;            // 0: kein Ring
        float share = 1;               // Lebensanteil (Füllung)
        uint32_t fill = 0, frame = 0;  // 0x00RRGGBB
        int reach = 0;                 // Reichweite gegen sich selbst
    };
    // Ring der Kreatur, 0 für den Helden.
    HealthRing health_ring(uint32_t creature_id) const;
    // Unter dem Mauszeiger mindestens 1 s (0x61258A).
    void hover_ring(uint32_t creature_id);
    // Gives up the attack; a stroke under way still plays to its end.
    void cancel();
    // A left click on the ground (the session orders the walk): gives up the attack and cuts the stroke under way, a
    // hit not yet fallen is lost (0x52F13D writes the walk order, 0x4EE030 makes it the action in any stroke).
    void cut_for_walk();
    // ---- Mehrspieler (combat_remote.cpp, coop/net_world.h) -----------------------------------------------------
    // Spieler: Schläge gegen Abbilder (Creature::remote) rechnet der Host; der Haken bekommt Kreatur und Schlag.
    using StrikeHook = std::function<void(uint32_t creature, const rules::StrikeContext& ctx)>;
    void set_strike_hook(StrikeHook f) { strike_hook_ = std::move(f); }
    // Host: Schlag eines anderen Spielers (Nummer player, 0 unbekannt) mit dessen Kampfwerten. Beute und Erfahrung
    // gelten dem Schläger (Stufe, Glück), die Kreatur wendet sich ihm zu. false, wenn sie nicht angreifbar ist.
    bool remote_strike(uint32_t creature_id, const rules::CombatBlock& attacker, rules::StrikeContext ctx,
                       uint8_t player = 0);
    // Spieler: das Abbild hat damage Leben verloren (Zahl, Ton); died: es ist gefallen (die Erfahrung schickt der
    // Host).
    void remote_result(uint32_t creature_id, int damage, bool died);

    // ---- Mehrspieler: die Helden der anderen Spieler beim Host ----------------------------------------------------
    // Kreaturen greifen sie an wie den eigenen Helden. Im Kampfzustand einer Kreatur steht kRemoteHeroBase + Nummer
    // als Gegner (Kennungen der Kreaturen bleiben darunter). Lage, Leben und Kampfwerte meldet der Spieler (Block,
    // Vitals), die Lage kommt aus den Lagen des Netzes.
    static constexpr uint32_t kRemoteHeroBase = 0x80000000u;
    static bool is_remote_hero_id(uint32_t id) { return id >= kRemoteHeroBase; }
    struct RemoteHero {
        uint8_t player = 0;
        uint32_t hero_class = 1;
        double x = 0, y = 0;
        int floor = 0;
        bool moving = false;
        bool has_block = false;
        rules::CombatBlock block;
        int health = 1, max_health = 1;
        bool dead = false;
    };
    // Legt den Helden an oder aktualisiert ihn (Lage und Zustand, der Block nur, wenn mit_block).
    void set_remote_hero(const RemoteHero& h, bool with_block);
    void remove_remote_hero(uint8_t player);
    const RemoteHero* remote_hero(uint8_t player) const;
    size_t remote_heroes() const { return remote_.size(); }
    // Ein Treffer einer Kreatur auf den Helden eines anderen Spielers; der Host rechnet ihn, der Spieler wendet ihn an.
    struct HeroHit {
        uint32_t attacker = 0;  // Kennung der Kreatur beim Host
        int damage = 0;
        int attacker_level = 1;
        int weapon_class = 0;
        uint32_t profile = 0;  // Tonprofil der Waffe
        int spell = 0;         // a spell the target may turn aside (art 1046), 0 none
        double hold = 0;       // seconds of stone or cage
        double knock = 0;      // units pushed away from the attacker (spell 29)
    };
    using HeroHitHook = std::function<void(uint8_t player, const HeroHit& hit)>;
    void set_hero_hit_hook(HeroHitHook f) { hero_hit_hook_ = std::move(f); }
    // Spieler: ein Treffer vom Host. Prüft die eigenen Abwehr (Sprung, Lichtschild), dann Niederschlag, Leben, Tod.
    void apply_remote_hit(const HeroHit& hit);
    // Erfahrung eines Spielers beim Host (Teilung in der Gruppe), der Haken schickt sie ihm.
    using ExperienceHook = std::function<void(uint8_t player, uint32_t xp, uint32_t creature)>;
    void set_experience_hook(ExperienceHook f) { experience_hook_ = std::move(f); }
    // Spieler: Erfahrung vom Host (mit Ereignis, Stufenaufstieg).
    void apply_remote_experience(uint32_t xp, uint32_t creature_id);
    // Wirkung einer Kunst auf ein Abbild (Rückstoß, Verwirrung, Bekehrung): der Spieler meldet sie dem Host.
    struct ArtEffect {
        enum class Kind : uint8_t { Knock = 1, Calm = 2, Convert = 3 } kind = Kind::Knock;
        double amount = 0;  // Rückstoß: Weg in Einheiten, sonst Sekunden
        double dx = 0, dy = 0;
    };
    using ArtEffectHook = std::function<void(uint32_t creature, const ArtEffect& e)>;
    void set_art_effect_hook(ArtEffectHook f) { art_effect_hook_ = std::move(f); }
    // Meldet die Wirkung dem Host, wenn die Kreatur ein Abbild ist; true dann.
    bool report_art_effect(uint32_t creature_id, const ArtEffect& e);
    // Host: Wirkung eines Spielers auf eine seiner Kreaturen (geprüft von coop/net_world.cpp).
    bool apply_art_effect(uint8_t player, uint32_t creature_id, const ArtEffect& e);
    // Heimatpunkt (+0x2B9): hier steht der gefallene Held auf. Startzelle, bis ein Skript ihn versetzt.
    CellPos& home() { return home_; }
    // Nächste angreifbare lebende Kreatur bis radius Einheiten um den Helden, 0 wenn keine.
    uint32_t nearest_enemy(double radius) const;

    // ---- Skriptbefehle (docs/module-script.md "SetHP, Attack und SetGroupState")
    // --------------------------------------------- SetHP (52, 0x48E280): Leben auf percent des Höchstwerts, ohne Rest;
    // Kennung 0 ist der Held. Eine Kreatur ohne Leben stirbt ohne Zutun des Helden (keine Beute, keine Erfahrung).
    void script_health(uint32_t creature_id, int percent);
    // Attack (92, 0x4A2B40) ohne Kampfkunst: die Kreatur greift das Ziel an (0 der Held), das Ziel erfährt nichts.
    void script_attack(uint32_t attacker, uint32_t target);
    // Ein Laufbefehl (GroupGoto) beendet den Kampf der Kreatur.
    void script_break_off(uint32_t creature_id);
    // SetCV (103): Kampfwerte aus den neuen Grundwerten, das Leben behält seinen Anteil (0x48E0B9).
    void refresh_block(uint32_t creature_id);
    // The soulcatcher (art 1044) takes a body before its 20 s (0x53E889). False: the body is held and stays.
    bool vanish_body(uint32_t creature_id);
    // Morph (79, 0x4A15A0): der Typ ist neu, Kampfwerte und Leben entstehen beim nächsten Gebrauch neu.
    void script_morph(uint32_t creature_id);
    // Nach der Todesfunktion: hat die Kreatur wieder Leben, steht sie mit vollem auf (0x53E915, 0x53E460).
    void finish_death(uint32_t creature_id);

    // Erfahrung über HeroCharacter::add_experience, mit Ereignis und Zählung beim Stufenaufstieg.
    void add_experience(uint32_t xp);

    const HeroFight& hero() const { return hero_; }
    int hero_health() const;
    int hero_max_health() const;
    int hero_level() const;
    // Die eine Stufe eines FillSector-Laufs (0x47D1AF) aus den Sektorstufen und der Heldenstufe.
    int roll_fill_level(int lowest, int highest);
    const GameData& data() const;  // Tabellen der Sitzung, für die Ausrüstung der Füllungen
    // Hat das Modell des Typs den Bewegungsplatz (0x4117B0)? Liest models.pak beim ersten Mal.
    bool model_has_motion(int32_t type, int slot);
    // Typwahl 0x5C7FA0 für eine Füllkreatur (Qualität 14, jede Klasse, der Held als Träger); seed ist der Zufall
    // des Aufrufers (derselbe Generator).
    uint32_t pick_fill_item(int category, int weapon_kind, int level, uint32_t& seed) const;
    // A save in which the hero lies dead: he lies here too, without paying for a second death.
    void lay_hero_dead();
    bool hero_dead() const { return hero_.phase == HeroFight::Phase::Dying || hero_.phase == HeroFight::Phase::Dead; }
    const CreatureFight* fight(uint32_t id) const;
    // Kampfzustand einer Kreatur (legt ihn bei Bedarf an); nullptr, wenn es die Kreatur nicht gibt.
    CreatureFight* ensure(uint32_t id);
    // A kept creature is back (kept_creatures.h): fights on with this level and health, 0 for all of its health.
    void reinstate(uint32_t id, int level, bool champion, int health);
    FightPose hero_pose() const;
    FightPose pose(uint32_t creature_id) const;

    // Funktionen der Kreaturen, die dieser Schritt ausgelöst hat (Tod, erstes Sehen des Helden). Die Sitzung führt sie
    // nach update() aus (eigene Festlegung): ein Skript, das Kreaturen erzeugt, trifft so keine laufende Schleife.
    struct ScriptCall {
        uint32_t creature = 0;
        std::string function;
        bool death = false;  // Todesfunktion: danach finish_death
    };
    std::vector<ScriptCall> take_script_calls();
    std::vector<CombatEvent> take_events();
    // Beute seit dem letzten Abholen (Paket interact legt sie ab); drops() zum Ansehen ohne Abholen.
    std::vector<LootDrop> take_drops();
    const std::vector<LootDrop>& drops() const { return drops_; }
    const std::vector<DamageNumber>& numbers() const { return numbers_; }
    const CombatStats& stats() const { return stats_; }
    // Unverwundbarkeit, die einzige Hilfe des Autopiloten (flow/autopilot.h): ein Treffer, der den Helden töten
    // würde, füllt stattdessen sein Leben und wird gezählt. Gehört nicht zum Spielstand.
    void set_hero_protected(bool on) { protected_ = on; }
    // Cheat (-cheat-kill): jeder Schlag des Helden trifft und tötet. Läuft über den normalen Treffer, also mit
    // Erfahrung, Beute und den Auslösern der Skripte. Gehört nicht zum Spielstand.
    void set_cheat_kill(bool on) { cheat_kill_ = on; }
    // Cheat (Menü, game/cheat_actions.h): Gegner bemerken den Helden nicht, wie unter der Wirkung von Tarnung
    // (wecken beim Umsehen und Verfolgen des Helden entfallen). Gehört nicht zum Spielstand.
    void set_cheat_unseen(bool on) { cheat_unseen_ = on; }
    bool cheat_unseen() const { return cheat_unseen_; }
    // Cheat: tötet alle feindlichen Kreaturen im Sichtbereich des Helden (Ebene, geladener Sektor, Sichtweite,
    // Sichtlinie) wie ein Schlag des Helden (Erfahrung, Beute, SetOnKill, Todesfunktion). Rückgabe: Zahl der Getöteten.
    int cheat_kill_in_sight();
    int take_hero_saves() {
        const int n = saves_;
        saves_ = 0;
        return n;
    }
    CombatSnapshot snapshot() const;
    // Spielstand laden: ersetzt den Kampfzustand (die Kreaturen der Sitzung müssen schon die geladenen sein).
    void restore(CombatSnapshot s);
    const rules::Balance& balance() const { return balance_; }
    rules::Random& random() { return random_; }
    rules::Difficulty difficulty() const { return difficulty_; }
    double time() const { return time_; }
    // Reichweite R zwischen Held und Kreatur (0x4DBC60): Mittel der Größen.
    int reach_to(uint32_t creature_id) const;
    // Größe eines Typs für die Reichweite (fight.md, Liste zu 0x4DBC60; 130 ohne eigene).
    static int type_size(int32_t type, bool armed);
    // Typen mit Marke: ketten ihre Schläge nur in einem von vier Fällen (fight.md "The strike's end and its chain").
    static bool chain_marked(int32_t type);
    // Würfe beim Herankommen (Lauf oder Gang, 0x4E13CD, 0x4E2130) und für die Todesbewegung (0x53EF90).
    static bool come_on_runs(rules::Random& r, int creature_class);
    static int death_clip_slot(rules::Random& r, bool has_228);
    // Angriffsvariante eines Schlags des Helden (0x546AF9..0x546BC1): 0, wenn es nur eine gibt (ohne Wurf).
    static int attack_variant_roll(rules::Random& r, int variants);
    // Kann der Typ beim Tod eine Blutfontäne würfeln (0x4281F0)?
    static bool bleeds(int32_t type, int creature_class, int gib_set);
    // Length and moments of a creature type's motion.
    MotionTiming timing(int32_t type, FightMotion kind, int weapon_class, int variant) const;

private:
    friend class CreatureSpells;
    friend class HeroArts;
    Creature* creature(uint32_t id);
    const Creature* creature(uint32_t id) const;
    void index_creatures() const;
    size_t slot_of(uint32_t id) const;
    void world_tick();
    void update_hero(double dt, bool tick);
    void hero_strike_hits(Creature* target);
    void hero_approach(Creature& t, double dt, bool tick, bool chain);
    void hero_follow(const Creature& t, double dt);
    void update_corpse(Creature& c, CreatureFight& f);
    void update_creature(Creature& c, CreatureFight& f, double dt, bool tick, bool look);
    // Where the foe of a creature stands, how near she has to come to strike and whether the foe is lost.
    struct FoeSpot {
        double x = 0, y = 0, dist = 0;
        int cell_x = 0, cell_y = 0, floor = 0;
        int reach = 0;
        bool lost = false;
    };
    FoeSpot foe_spot(const Creature& c, const CreatureFight& f) const;
    void update_strike(Creature& c, CreatureFight& f, const FoeSpot& foe);
    void end_strike(Creature& c, CreatureFight& f, const FoeSpot& foe);
    void decide_engaged(Creature& c, CreatureFight& f, const FoeSpot& foe);
    bool try_flee(Creature& c, CreatureFight& f, double d, int creature_class);
    void hero_start_strike(uint32_t target);
    // art: Treffer einer Kampfkunst oder eines Zaubers (spell: ohne Waffentöne), ohne Reichweitenprobe.
    // arrow > 0: ein Pfeil mit diesem Schadensfaktor, ohne Reichweitenprobe.
    void strike_items(Creature& c, CreatureFight& f, rules::StrikeResult& hit, const rules::StrikeContext& ctx);
    void land_flyer(Creature& c, CreatureFight& f);
    void split_target(const Creature& c, CreatureFight& f);
    void finish_splits();
    bool terror(Creature& c, CreatureFight& f, int bronze);
    void hero_land_hit(Creature& target, const rules::StrikeContext* art = nullptr, float arrow = 0);
    void creature_start_strike(Creature& c, CreatureFight& f, bool chained);
    void creature_land_hit(Creature& c, CreatureFight& f);
    // Das, was der Held nach einem Treffer erleidet: Niederschlag, Leben, Zahl, Ton, Tod (auch für Treffer vom Host).
    void hero_takes_damage(uint32_t attacker, int attacker_level, int damage, uint32_t profile);
    // Leben, das ihm ohne Schlag, Widerstand und Niederschlag genommen wird (Sonne auf der Nachtform, 0x560BBE).
    void hero_burns(int damage);
    void hero_drained(int damage);    // like hero_burns, but it can kill
    void number_on_hero(int damage);  // rote Schadenszahl über ihm
    void strike_creature(Creature& c, CreatureFight& f);
    // Mehrspieler (combat_remote.cpp): Schlag einer Kreatur gegen den Helden eines Spielers.
    void strike_remote_hero(Creature& c, CreatureFight& f);
    // Gegner suchen: der nächste lebende Held (eigener oder Spieler); 0 der eigene, sonst kRemoteHeroBase + Nummer.
    uint32_t pick_player_target(const Creature& c, const CreatureFight& f) const;
    // Wecken durch einen Helden eines Spielers (beim Umsehen); gibt den Kampfzustand zurück (ensure).
    CreatureFight* wake_for_remote(Creature& c, CreatureFight* f);
    // Ort des Gegners einer Kreatur, wenn er ein Held eines Spielers ist.
    bool remote_target_point(uint32_t target, double* x, double* y) const;
    int reach_to_remote(const Creature& c, const RemoteHero& hero) const;
    // Erfahrung einer Tötung unter den Mitgliedern teilen (Held und Helden der Spieler nahe der Leiche).
    void share_experience(const Creature& c, uint32_t pool, uint8_t killer);
    RemoteHero* remote_mut(uint32_t target);
    // Gegner aufgeben: die eigene KI übernimmt wieder.
    void stand_down(Creature& c, CreatureFight& f);
    // Alarm der Gruppe einer Kreatur mit Zufall 1 zu one_in (combat_group.cpp).
    void alarm_group(const Creature& from, uint32_t target, int one_in);
    // Vom Helden getroffen oder verfehlt: ein Feind wendet sich ihm zu und ruft seine Gruppe.
    void turn_on_hero(Creature& c, CreatureFight& f);
    // Eine Leiche mit Leben steht auf, wo sie liegt.
    void rise(Creature& c, CreatureFight& f);
    // Wer getötet hat: None ohne Töter (SetHP 0), den SetOnKill nicht zählt (0x534F60); Follower ist Gefolge oder
    // bekehrt und bringt dem Helden Beute und Erfahrung wie er selbst (0x533CD2, Liste +0x39C).
    enum class Slayer : uint8_t { None, Other, Follower, Hero };
    void kill(Creature& c, CreatureFight& f, Slayer by, const rules::LastBlow* blow = nullptr);
    // combat_second_life.cpp: what a blow means for an undead, whether this death is only its first, and its rising.
    // Killed without a blow (SetHP 0, terror, cheat): dead for good.
    rules::LastBlow blow_of(const rules::StrikeResult& strike) const;
    rules::LastBlow hero_blow(const rules::StrikeResult& strike, bool art) const;
    bool falls_to_rise(Creature& c, CreatureFight& f, const rules::LastBlow& blow);
    void rise_when_due(Creature& c, CreatureFight& f);
    // Who was killed for good: last foe, loot, experience and the scripts' count.
    void credit_kill(Creature& c, CreatureFight& f, Slayer by);
    void count_kill(const Creature& c);
    void count_region_kill(const Creature& c);
    void reward(Creature& c, const CreatureFight& f, const CreatureRecord& rec);
    void tick_potions(double dt);  // combat_potions.cpp
    void pay_experience(const Creature& c, const CreatureFight& f, const CreatureRecord& rec, const RemoteHero* killer);
    int own_greed() const;
    const CreatureRecord& paying_record(const Creature& c, const CreatureRecord& rec) const;
    bool holds_weapon(uint32_t type) const;
    // Waffe in der Hand einer Kreatur (Typ, 0 keine) und ihre Waffenklasse (14 zählt als 12).
    uint32_t creature_weapon(const Creature& c) const;
    int creature_weapon_class(const Creature& c) const;
    // The weapon in its hand falls to the ground.
    void drop_weapon(Creature& c, const CreatureFight& f);
    void lay_down(const Creature& c, const rules::DropItem& item);
    bool doll_exists() const;
    uint32_t creature_weapon_profile(const Creature& c) const;
    // Puts the creature into the fight with full health, replacing what was known of it.
    CreatureFight* enlist(const Creature& c, int level, bool champion);
    // Macht die Gegenstände einer Kreatur auf ihrer Stufe und rechnet ihren Kampfblock.
    void make_creature_block(const Creature& c, const CreatureRecord& rec, CreatureFight& f, bool champion = false);
    void change_side_values(uint32_t id, CreatureFight& f);
    void roll_blood(int32_t type);
    void hero_dies();
    void respawn();
    const rules::CombatBlock& hero_block() const;
    void set_hero_health(int h);
    void update_weapon();
    void emit(CombatEvent::Kind k, uint32_t actor, uint32_t target, int amount, double x, double y, int floor,
              uint32_t profile = 0, int group = -1);
    void face_hero_to(double x, double y);
    void footsteps(double dt);
    bool sees(const Creature& c) const;
    bool sees_cell(const Creature& c, int cx, int cy) const;
    // Sieht die Kreatur den Helden so, dass ihre Sichtfunktion läuft (sdk_WAKE 0x59F580)?
    bool catches_sight(const Creature& c) const;
    bool hero_unseen() const;  // Cheat oder Tarnung: die Gegner bemerken den Helden nicht
    int weapon_woosh_profile(int weapon_class) const;

    GameSession& s_;
    rules::Balance balance_;
    rules::LootTables loot_;
    rules::DropMemory drop_memory_;  // nicht im Spielstand (vermutet, dass auch die Exe die Globalen nicht speichert)
    rules::Random random_;
    rules::Difficulty difficulty_ = rules::Difficulty::Bronze;
    MotionLookup motions_;
    BoneLookup bones_;
    // Set while a thrown weapon lands its blow (arts_throw.cpp): the strike is made with this block.
    const rules::CombatBlock* thrown_block_ = nullptr;
    StrikeHook strike_hook_;
    HeroHitHook hero_hit_hook_;
    ExperienceHook experience_hook_;
    ArtEffectHook art_effect_hook_;
    std::vector<RemoteHero> remote_;  // Helden der Spieler (Host)
    uint8_t killer_player_ = 0;       // Spieler, dessen Schlag gerade rechnet (Beute und Erfahrung), 0 der eigene Held
    std::shared_ptr<const ModelPak> model_pak_;  // nur für model_has_motion
    std::unordered_map<int32_t, int> model_of_;  // Typ -> Eintrag: die Namenssuche läuft über das ganze Archiv
    std::unique_ptr<HeroArts> arts_;
    std::unique_ptr<CreatureSpells> spells_;
    HeroFight hero_;
    struct Split {
        int type, level, floor, health;
        double x, y;
    };
    std::vector<Split> splits_;
    std::unordered_map<uint32_t, CreatureFight> fights_;
    // Kennung und Platz in Population::creatures(), nach Kennung sortiert.
    mutable std::vector<std::pair<uint32_t, size_t>> index_;
    std::vector<CombatEvent> events_;
    std::vector<ScriptCall> calls_;
    std::vector<DamageNumber> numbers_;
    std::vector<LootDrop> drops_;
    CombatStats stats_;
    bool protected_ = false;
    bool cheat_kill_ = false;
    bool cheat_unseen_ = false;
    int saves_ = 0;
    double time_ = 0, tick_acc_ = 0, look_acc_ = 0;
    CellPos home_;
};

}  // namespace sacred::game
