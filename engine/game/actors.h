#pragma once
// Spielobjekte der Skripte (Meilenstein 8 und 9, erster Teil): Kreaturen aus CreateNPC und FillSector, Objekte
// aus CreateObj (Truhen, Fässer, Türen ...), ihre Typdaten aus Items.pak und Creature.pak, Lage, Heimat, Weg und
// Gangart. Ohne Windows-Header, ohne Renderer; gezeichnet wird in engine/scene (actor_scene.h).
//
// Herkunft (OpenSacred, nur gelesen, kein Code übernommen):
//   docs/02-data-formats.md §7.3 "CreateNPC operands": erstes 02 Typ = Items.pak-Platz des Modells, weitere 02
//     Ausrüstung, 04 Zelle oder DefPos-Name, 03 Richtung in Grad (ohne: rand() % 361), Lage (Zelle + 0,5) * 53,66563;
//     die Marken ohne Nutzlast bilden das Flagwort +0x1F4 (12 -> 1, 13 -> 2, 14 -> 0, 2B -> 8, 2E -> 0x10,
//     30 -> 0x20, 2F/31 -> 0x40, 32 -> 0x80, 42 -> 0x400, 43 -> 0x800, 44 -> 0x1000, 46 -> 0x4000, 4C -> 0x8000;
//     45, 50, 74 fügen 0x2000, 0x10000, 0x8000000 hinzu); 08 feindlich, 0E friedlich.
//   §7.3 "CreateObj": 02 Typ, 04 Zelle, 03 Richtung (nur > 0, sonst Items.pak +0x57), 20 Weltpunkt des Modells,
//     29 Auslöser, 41 Inhalt; ohne 04 entsteht das Objekt am Weltpunkt.
//   docs/re/spawning.md "A type without a record": Typ ohne Creature.pak-Satz geht mit 100 (Gehen) und 200
//     (Laufen); docs/re/movement.md "The speed": Tempo = Satz * GameSpeed * Takt / 100, Takt 130.
//   docs/re/ai.md "The peaceful creatures' behaviours": Listen der Tiertypen (0x40 Wildtiere, 0x10 Nutztiere),
//     Kategorie 0x20 der Typen 163 bis 166 (Krabbe, Fische) bewegt sich nie.
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/coords.h"
#include "game/game.h"
#include "model/math3d.h"

namespace sacred {
class ItemTable;
class CreatureTable;
}  // namespace sacred

namespace sacred::game {

// Woher ein Objekt kommt: bestimmt, ob es beim Verlassen seines Sektors verschwindet (docs/re/spawning.md
// "The sectors' functions": Objekte der Enter-Funktionen und der Füllungen gehen mit dem Sektor, die des
// Startskripts, der Init-Funktionen und der Quests bleiben).
enum class Origin : uint8_t { Start, Init, Enter, Fill, Script };
const char* origin_name(Origin o);

struct ActorType {
    int32_t type = -1;
    bool used = false;           // Items.pak-Platz belegt
    std::string model;           // Items.pak +0x37 (Modellname, z. B. "SOLDIER.GRN")
    uint8_t category = 0;        // Items.pak +0x2E
    uint8_t creature_class = 0;  // Creature.pak +0x04, 0 ohne Satz
    bool has_record = false;
    uint16_t speed_walk = 100;  // Creature.pak +0x26 (ohne Satz 100)
    uint16_t speed_run = 200;   // Creature.pak +0x28 (ohne Satz 200)
    float angle = 0;            // Items.pak +0x57, Blickwinkel beim Erzeugen eines Objekts
    uint32_t texture = 0;       // Items.pak +0x08, texture.pak-Satz des Modells (0 keiner)
    uint32_t hit_size = 50;     // Items.pak +0x14, 0 heißt 50 (0x428CE0): Größe der Schattenpunkte
    bool no_shadow = false;     // Creature.pak +0x06 Bit 0x10 (NOSHADOW, 0x426D30)
};

// Typdaten für Kreaturen und Objekte, zwischengespeichert je Typ.
class ActorTypes {
public:
    ActorTypes(const ItemTable& items, const CreatureTable& creatures, double game_speed);
    const ActorType& get(int32_t type);
    double game_speed() const { return game_speed_; }
    // Takt 130 (docs/re/movement.md "The speed": 130 für jede Kreatur außer Pferden und Waldelfe; die Ausnahmen
    // sind hier nicht nachgebaut, vermutet ausreichend für Umherlaufen).
    static constexpr double kPace = 130.0;
    double walk_speed(int32_t type) { return move_speed(get(type).speed_walk, game_speed_, int(kPace)); }
    double run_speed(int32_t type) { return move_speed(get(type).speed_run, game_speed_, int(kPace)); }
    double clip_rate() const { return game_speed_ * kPace / 100.0; }

private:
    const ItemTable& items_;
    const CreatureTable& creatures_;
    double game_speed_;
    std::unordered_map<int32_t, ActorType> cache_;
};

// Flagwort +0x1F4 aus den Marken eines CreateNPC-Datensatzes (Tags ohne Nutzlast), siehe Kopf. hostile wird
// 1 (08), 0 (0E) oder bleibt -1.
uint32_t creature_mode_flags(const std::vector<uint8_t>& tags, int* hostile);
// Is a creature of this side (+0x1F0, the type's Creature.pak class unless a script sets another) a foe of the
// heroes (side 1)? Column 1 of the client's side table 0x890A30, asked by 0x423580.
bool side_hostile(uint32_t side);
// Flags, die der Kreaturenmacher einer Füllung (FillSector) einem friedlichen Tier gibt (docs/re/ai.md, Liste
// in "The peaceful creatures' behaviours"): 0x40 Wildtiere, 0x10 Nutztiere, sonst 0.
uint32_t fill_animal_flags(int32_t type);

// Bewegungsart wie beim Helden (game.h), hier mit Gehen.
enum class Stride : uint8_t { Stand = 0, Walk = 1, Run = 2 };

// Gefolge des Helden, Bits des Flagworts +0x1F4 (docs/module-game.md "Gefolge"): 4 Begleiter (SetNPCState 37 und 71,
// 0x462A99), 0x100 mitkämpfender Gefolgsmann (4B, 0x54CF70). Die Exe führt daneben eine Liste am Helden (+0x39C);
// sie ist hier genau die Kreaturen mit einem der Bits, weil nur Anwerben und Entlassen sie ändern: ein späteres
// Flagwort lässt beide stehen (0x461695).
constexpr uint32_t kFollowCompanion = 0x4;
constexpr uint32_t kFollowFighter = 0x100;
constexpr uint32_t kFollowMask = kFollowCompanion | kFollowFighter;
// Art des Gefolges beim Anwerben (hire).
enum class Follow : uint8_t { Companion, Fighter };
// Dienste im Flagwort +0x200 (Marken 23, 24, 25 von CreateNPC und SetNPCState, Fälle 0x482CE0, 0x482CC5, 0x482CD4
// und 0x48BFB8, 0x48BF8E, 0x48BFA3).
constexpr uint32_t kServiceSmith = 0x1000, kServiceTrader = 0x2000, kServiceMaster = 0x4000;
// Pferdehändler: Marke 64 (HorseMerchant) von CreateNPC und SetNPCState setzt Bit 0x4000000 des Flagworts +0x200
// (docs/module-horses.md).
constexpr uint32_t kServiceHorseTrader = 0x4000000;

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder nach Bedeutung geordnet, wenige hundert Stück.
struct Creature {
    uint32_t id = 0;
    std::string name;  // 01 des CreateNPC ("res:<n>"), leer bei Füllungen
    int32_t type = -1;
    std::vector<int32_t> equipment;
    int level = 0;  // FillSector gibt seinem ganzen Lauf eine Stufe (0x47D1AF); 0: beim ersten Kampfkontakt würfeln
    Origin origin = Origin::Start;
    int origin_sx = -1, origin_sy = -1;  // Sektor der erzeugenden Sektorfunktion
    bool hostile = false;
    bool foe_by_item = false;  // an animal, hostile only through the hero's effect 864 (animal_foes.h)
    uint32_t flags = 0;        // Flagwort +0x1F4 (Verhalten)
    bool flags_set = false;    // Flagwort schon festgelegt (Enter-Kreaturen ohne Marken bekommen es beim ersten Takt)
    uint32_t services = 0;     // Dienste (kService..., +0x200); im Spielstand im Abschnitt TRAD (interact/trade.h)
    int32_t group = 0;
    uint8_t spell = 0;    // +0x2B6: the spell a script gave it (tag 0x67), 0 the type's own choice
    bool dialog = false;  // hat einen Dialog (SetNPCState 09): steht still (docs/re/ai.md)
    // Erweiterung Paket interact: Name des Dialogs (09 von CreateNPC und SetNPCState, NPC_TalkTo), leer ohne;
    // DelDlg leert ihn (OpenSacred docs/re/netscript.md "Dialogues").
    std::string dialog_name;
    // Speed of its own time this frame (effect 15, the Mage's frost ring): walk, clips and strikes. Set by HeroArts.
    double time_factor = 1.0;
    bool gone = false;  // entfernt (DelNPC, Sektor verlassen), wird beim nächsten Aufräumen gelöscht
    // Funktionen der Kreatur, im Original eine Liste (Kennung, Name) am Skriptmanager (0xAACF80 +0x358): 05 von
    // CreateNPC und SetNPCState läuft beim Tod, 60 beim ersten Sehen des Helden (docs/module-script.md
    // "Funktionen der Kreaturen"). sight_pending ist dort Bit 0x400000 des Flagworts.
    std::string death_function;
    std::string sight_function;
    bool sight_pending = false;
    bool dead = false;  // getötet (Leiche oder Todesbewegung); steht nicht im Stand, folgt aus dem Kampfzustand
    // Skriptbewegung (PlayAnim): Platz (0 keine), Zeit und Dauer; nicht im Spielstand.
    int scripted_clip = 0;
    double scripted_clip_time = 0, scripted_clip_length = 0;
    // Art 1010 (arts_gladiator.cpp): the clip shown once and held, and the height above the ground; only shown.
    int pose_slot = 0;
    double pose_time = 0, lift = 0;
    bool queued = false;  // hat eine Warteschlange (script_scene.h): eigene Entscheidungen ruhen

    double x = 0, y = 0;  // Welteinheiten
    int floor = 0;
    double home_x = 0, home_y = 0;
    int home_floor = 0;
    double dir_x = 1, dir_y = 1;  // Richtung im Raster
    Stride stride = Stride::Stand;
    std::vector<WayPoint> way;
    std::vector<int> way_floor;  // Ebene nach dem Erreichen des Wegpunkts
    size_t next = 0;
    bool on_stairs = false;  // wie Flag 0x100: eine Treppe wechselt nur beim Betreten von außerhalb
    double clip_time = 0;    // Zeit in der laufenden Bewegung (schon mit Takt)
    double clip_phase = 0;   // Versatz, damit gleiche Kreaturen nicht im Gleichschritt stehen
    double timer = 0;        // eigener Wecker (docs/re/ai.md "Dormant and awake")
    bool awake = false;
    // NPC_Goto, solange der Zielsektor nicht geladen ist: wird nachgeholt (Skripte laufen schon beim Laden).
    bool goto_pending = false;
    double goto_x = 0, goto_y = 0;
    int goto_floor = -1;  // Ebene des NPC_Goto: die des Befehls, bei 0 die der Kreatur beim Befehl (0x49E210)
    // Skriptweg wird wieder gesucht (0x4F4770): seit wann, von wo, ob er gesucht (nicht gerade) war.
    double search_age = 0, search_x = 0, search_y = 0;
    bool searched = false;
    bool scripted = false;  // läuft einen Skriptweg: eigene Entscheidungen ruhen bis zum Ziel
    bool fighting = false;  // im Kampf oder tot (game/combat.h): Entscheidungen der KI ruhen, der Kampf führt
    bool remote = false;    // Mehrspieler: Abbild einer Kreatur des Hosts (coop/net_world.h), ohne KI
    // Stockwerk an der Stelle schon geprüft (CreatureBrain::settle); nicht im Spielstand, nach dem Laden neu.
    bool settled = false;

    int cell_x() const { return unit_to_cell(x); }
    int cell_y() const { return unit_to_cell(y); }
    int sector_x() const { return cell_x() >> 6; }
    int sector_y() const { return cell_y() >> 6; }
    bool moving() const { return next < way.size(); }
    // An animal that is a foe only through effect 864 keeps to its word: it grazes or flees and starts no fight.
    bool grazes() const { return foe_by_item && (flags & 0xF0u) != 0; }
    // Im Gefolge des Helden: Bedingung 40 und Folgen. Ein Toter ist nicht mehr dabei (0x54D380).
    bool follows() const { return (flags & kFollowMask) != 0 && !gone && !dead; }
};

// Anwerben durch den Helden (0x54CF70): alle Verhaltensmarken weg, friedlich. Fighter: die Bits des Tags 4B, sonst
// wird aus 0x100 die 4 (0x462A99).
void hire(Creature& c, Follow kind);
// Entlassen (0x54D380): nur für ein Mitglied des Gefolges; es bleibt stehen, weit von zu Hause zieht die Heimat mit.
void dismiss(Creature& c);

// Funktionen, die ein Tod und SetNPCState 05 nicht aus der Liste nehmen: Namen mit "wegw" am Anfang (0x464482).
bool survives_death(const std::string& function);

struct WorldObject {
    uint32_t id = 0;
    std::string name;
    int32_t type = -1;
    Origin origin = Origin::Start;
    int origin_sx = -1, origin_sy = -1;
    int cx = 0, cy = 0, floor = 0;  // Zelle (04) oder Zelle unter dem Weltpunkt
    double x = 0, y = 0;            // Mitte der Zelle in Welteinheiten (Lage für Wege, Auslöser)
    bool has_point = false;         // 20: Weltpunkt des Modells
    double px = 0, py = 0;          // Weltpunkt in Welteinheiten
    double heading = 0;             // Grad auf dem Bildschirm (0 rechts, 90 unten)
    std::string trigger;            // 29
    std::string contents;           // 41
    bool gone = false;
    // Erweiterung Paket interact: Bewegung des Modells. 0 Ruhelage, 170 MOTION_ACTIVATE (öffnen), 171
    // MOTION_DEACTIVATE (schließen), gespielt ab pose_time (Spielzeit in Sekunden) und am Ende gehalten
    // (OpenSacred docs/re/containers.md "The container (cChest3D)": Plätze 170 und 171).
    uint16_t pose = 0;
    double pose_time = 0;
    // Erweiterung Paket interact: liegender Gegenstand. Gezeichnet wird das Modell in seiner Ruhelage, um tilt
    // gedreht (Bogenmaß um x, y, z; interact/ground_pose.h), mit der Textur seines Typs.
    bool lying = false;
    Vec3 tilt;
    double lift = 0;  // above the ground while it flies (game/arts_throw.cpp)
    int sector_x() const { return cx >> 6; }
    int sector_y() const { return cy >> 6; }
};

// Richtung im Raster zu einem Winkel auf dem Bildschirm (0 Grad rechts, 90 unten): docs/02 §7.3, 0x44DDC0 und
// 0x622660: (cos + 2 sin, 2 sin - cos), normiert.
void heading_to_grid(double degrees, double& dx, double& dy);

// Winkel (0 bis pi) zwischen zwei Richtungen im Raster, auf der Fläche des Bildschirms gemessen (0x59F810).
double screen_angle_between(double ax, double ay, double bx, double by);

// Alle Kreaturen und Objekte der Welt. Kennungen sind fortlaufend und eindeutig.
class Population {
public:
    Creature& add_creature(Creature c);
    WorldObject& add_object(WorldObject o);

    std::vector<Creature>& creatures() { return creatures_; }
    const std::vector<Creature>& creatures() const { return creatures_; }
    std::vector<WorldObject>& objects() { return objects_; }
    const std::vector<WorldObject>& objects() const { return objects_; }

    // Nach Namen (ohne Rücksicht auf Groß- und Kleinschreibung); die zuletzt erzeugte gewinnt.
    Creature* find_creature(const std::string& name);
    WorldObject* find_object(const std::string& name);
    // Entfernt Kreatur und Objekte dieses Namens (DelNPC/DelOBJ). Zahl der entfernten.
    int remove_named(const std::string& name);
    // Removes the living members of the script group and leaves its dead. Returns how many went.
    int remove_living_group(int32_t group);
    // Entfernt die Objekte der Enter-Funktionen und Füllungen, die im Sektor stehen (Verlassen des Sektors).
    int remove_sector_transients(int sx, int sy);
    // Löscht entfernte aus den Listen (Kennungen bleiben).
    void compact();

    size_t living_creatures() const;
    size_t present_objects() const;
    size_t count(Origin o, bool creatures) const;

    // Nächste Kennung (Spielstand, savegame.h).
    uint32_t next_id() const { return next_id_; }
    // Spielstand laden: ersetzt alle Kreaturen und Objekte samt ihren Kennungen (aufsteigend je Liste) und die
    // nächste Kennung, die Namenslisten werden aus den nicht entfernten neu aufgebaut (die zuletzt erzeugte gewinnt).
    void restore(std::vector<Creature> creatures, std::vector<WorldObject> objects, uint32_t next_id);

private:
    std::vector<Creature> creatures_;
    std::vector<WorldObject> objects_;
    std::unordered_map<std::string, uint32_t> creature_names_, object_names_;
    uint32_t next_id_ = 100;  // unter 100 bleibt für Helden frei (das Original: Kennungen bis 16 sind Spieler)
};

}  // namespace sacred::game
