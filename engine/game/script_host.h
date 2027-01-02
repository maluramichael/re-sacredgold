#pragma once
// Skript-Host des Spiels: verbindet den NetScript-Interpreter (engine/script) mit der Welt. Kreaturen und Objekte
// der Skripte entstehen als Spielobjekte (actors.h), Zufallsfüllungen der Sektoren (FillSector) mit den Werten
// von SpawnValues, Laufbefehle und Teleport gehen an die Kreaturen, Startposition, Musik, Filme, Töne und
// Questlog werden als Aufträge oder Zustand gesammelt. Ohne Windows-Header.
//
// Dazu SectorRunner: führt die Sektorfunktionen Sector<x><yyy>Init (einmal) und ...Enter (bei jedem Betreten)
// für die 3 x 3 Sektoren um den Sektor des Helden aus und entfernt beim Verlassen die Objekte der Enter-
// Funktionen und Füllungen (OpenSacred docs/re/spawning.md "The sectors' functions", dort am Code gelesen). Die
// Regionsfunktionen Region<n>Init, ...Enter und ...Exit gehören dazu (region_runner.cpp).
// Abweichung (eigene Festlegung): die Funktionen laufen erst, wenn der Sektor geladen ist (kein Laden im
// Vordergrund). Die lebenden Füllkreaturen eines verlassenen Sektors kommen wieder (kept_creatures.h).
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/script_hooks.h"
#include "game/script_items.h"
#include "game/script_scene.h"
#include "game/script_world.h"
#include "script/interpreter.h"

namespace sacred::events {
class Bus;
}

namespace sacred::game {

class Terrain;
class SectorStore;
class Combat;
class Horses;
class KeptCreatures;

// Werte von SpawnValues (Typ 100) je Sektor: Dichte in Prozent, niedrigste und höchste Stufe
// (docs/re/spawning.md "The sector's level").
struct SpawnValues {
    int density = 50;
    int lowest = 0, highest = 0;
    bool set = false;
};

// MakeGroup (Typ 115): Ausrüstungsregel für die Kreaturen der Füllungen eines Enter (docs/re/spawning.md
// "MakeGroup"). FillSector gibt danach Waffen und Rüstung (fill_items).
struct GroupRule {
    std::vector<int32_t> types;
    int32_t pool[3] = {-1, 0, -1}, chance[3] = {0, 0, 0};
    std::string name;
    std::vector<std::string> spells;
};

struct MusicRequest {
    std::string name;  // Datei unter mp3/ ohne Endung, leer: Kennung
    uint32_t id = 0;   // Musik-Kennung (6500 bis 6717), 0 unbekannt
    bool jingle = false;
    int control = -1;  // SetScriptSoundControle: 1 Skript hält den Ton, 0 gibt ihn zurück; -1: kein solcher Befehl
};

// Zeitgeber eines Skripts (SetTimer 56, 0x4982D0; Eintrag 0x4C Byte: Kennung, Zeit, Moment, Funktion).
struct ScriptTimer {
    int32_t id = 0;
    int32_t minutes = 0;  // 38: Spielminuten
    int64_t set_at = 0;   // gestellt in dieser Spielminute (clock.h game_minutes)
    std::string function;
};

// Veränderlicher Zustand des Hosts für Spielstände (savegame.h): Zufall, Startposition, Zähler, Questlog,
// SpawnValues je Sektor, MakeGroup-Regeln und der Zusammenhang der laufenden Funktion.
struct HostSnapshot {
    uint32_t seed = 1;
    Origin origin = Origin::Script;
    int sx = -1, sy = -1;
    bool start_found = false;
    CellPos start;
    int64_t gold = 0, experience = 0;
    std::map<int32_t, std::vector<std::pair<int32_t, std::string>>> log;
    std::map<int32_t, script::QuestEvent> quest_states;
    std::map<int, SpawnValues> spawn_values;
    std::vector<GroupRule> rules;
    MusicRequest music;  // letztes PlayMusic; der Ton liest es nach dem Laden nicht (flow/soundtrack.h)
    std::vector<ScriptTimer> timers;
    SceneState scene;  // Modi, Blickpunkt und Warteschlangen (script_scene.h)
};

// Gegenstand, den ein Skript dem Helden direkt gibt (CreateObj mit 61 oder 62 ohne 8E). Hier kommt er in den
// Rucksack, ohne Platz bleibt er an der Stelle des Datensatzes liegen, und dann läuft seine Funktion 41 (0x48691E).
// Ob die Exe ihn außer in ihre Liste der Questgegenstände (0x4868F6) auch in den Rucksack legt, ist offen
// (docs/module-interact.md).
struct GivenItem {
    int32_t type = 0;
    std::string name;       // 01: Bedingung 3A fragt danach
    std::string function;   // 41
    uint32_t creature = 0;  // Kreatur der Funktion, die ihn gab
};

struct HostStats {
    std::map<uint16_t, uint64_t> world_ops;    // an world_record übergebene Typen
    std::map<uint16_t, uint64_t> handled_ops;  // davon mit Wirkung umgesetzt
    uint64_t npcs = 0, npcs_unresolved = 0;
    uint64_t objects = 0, objects_unresolved = 0, objects_to_hero = 0;
    uint64_t fills = 0, fill_creatures = 0;
    uint64_t gotos = 0, teleports = 0, removed = 0;
    uint64_t sounds = 0, dialogs = 0;
    uint64_t quest_pool_checks = 0;  // CheckForQuestPool (25): Suchen in der Liste der Vorlagen
    uint64_t client_var_reads = 0;   // GetClientVars (119): Lesungen der Werte einer dynamischen Quest
    uint64_t rejects = 0;            // RejectQuest (126): Sprüche des Helden
};

class GameScriptHost final : public script::ScriptHost {
public:
    GameScriptHost(Population& pop, ActorTypes& types, CreatureBrain& brain, Terrain& terrain);

    // Zusammenhang der folgenden Datensätze: wer erzeugt (Startskript, Sektorfunktion, Quest) und für welchen
    // Sektor (SpawnValues, FillSector).
    void begin(Origin origin, int sx = -1, int sy = -1);
    Origin origin() const { return origin_; }
    // Lage des Helden für "CPOS:hero" und die Füllungen (Stufe 1 bis zum Kampfpaket).
    void set_hero(const Hero* hero) { hero_ = hero; }
    // Kampf für SetHP und Attack. Das Startskript läuft vor ihm: seine Befehle warten, bis er da ist.
    void set_combat(Combat* combat);
    // Pferde (game/horses.h): CreateNPC und SetNPCState melden ihre Marken 90, 1F und 63 dorthin.
    void set_horses(Horses* h) { horses_ = h; }
    // Decides whether a fill makes anything; without it every fill does.
    void set_kept(KeptCreatures* kept) { kept_ = kept; }
    // Ereignisbus der Sitzung (events/events.h): meldet erledigte Quests.
    void set_events(events::Bus* b) { events_ = b; }
    // Spielzeit der Sitzung in Sekunden, für den Moment der Zeitgeber.
    void set_clock(const double* seconds) { clock_ = seconds; }
    // Klasse (1 Seraphim ... 9 Dämonin) und Schwierigkeit (0 Bronze ...) des eigenen Helden: RejectQuest spricht mit
    // seiner Stimme, die Questbits (HeroQBit, Bedingungen 9B und 9C) gelten je Schwierigkeit.
    void set_hero_class(uint32_t hero_class) { hero_class_ = hero_class; }
    void set_difficulty(int difficulty) { difficulty_ = (std::min)((std::max)(difficulty, 0), 4); }
    // Zahl der Vorlagen der dynamischen Quests (Beginn jeder Kette SetClientVars in QuestPoolCode.bin, in allen
    // ausgelieferten Bäumen 0), gegen die CheckForQuestPool sucht.
    void set_quest_templates(size_t count) { quest_templates_ = count; }
    // Questbit des Helden in der aktuellen Schwierigkeit (HeroQBit, 0x424D50): 0 bis 159, sonst nie gesetzt.
    bool hero_qbit(int bit) const;
    // Waffenpools des Interpreters (Waffenpool 114): vom Startskript gefüllt, danach von wea.bin ersetzt (set_combat).
    const std::vector<std::vector<uint32_t>>& weapon_pools() const { return weapon_pools_; }

    // Zeitgeber (0x416F00): der erste, dessen Zeit um ist. Nach seinem Lauf gehen alle mit seiner Kennung, auch ein
    // von ihm selbst neu gestellter.
    bool due_timer(int64_t now, ScriptTimer& out) const;
    void remove_timers(int32_t id);
    const std::vector<ScriptTimer>& timers() const { return timers_; }
    // Erweiterung Paket interact: Empfänger für Dialoge, Auslöser, Behälter und Quests (script_hooks.h).
    void set_hooks(ScriptHooks* hooks) { hooks_ = hooks; }
    ScriptHooks* hooks() const { return hooks_; }

    // ScriptHost
    void create_npc(const script::NpcSpawn& spawn, const script::CallContext& ctx) override;
    void create_object(const script::ObjectSpawn& spawn, const script::CallContext& ctx) override;
    void remove_object(const std::string& name, const script::CallContext& ctx) override;
    void teleport(const std::string& who, const script::ScriptPosition& to, const script::CallContext& ctx) override;
    void npc_goto(const std::string& who, const script::ScriptPosition& to, const script::CallContext& ctx) override;
    void group_goto(int32_t group, const script::ScriptPosition& to, bool jump,
                    const script::CallContext& ctx) override;
    void give_experience(int32_t amount, const script::CallContext& ctx) override;
    void give_gold(int32_t amount, const script::CallContext& ctx) override;
    void play_sound(const std::string& name, const script::CallContext& ctx) override;
    bool queue_sound(const std::string& name, const std::string& who, const script::CallContext& ctx) override;
    bool queue_call(const std::string& function, const std::string& who, const script::CallContext& ctx) override;
    void set_start_position(int32_t x, int32_t y, int32_t layer) override;
    void quest_log(int32_t quest, int32_t kind, const std::string& text_key) override;
    void quest_event(int32_t quest, script::QuestEvent ev) override;
    void dialog_text(const std::string& text_key, const script::CallContext& ctx) override;
    void dialog_text_append(const std::string& text_key, bool append, const script::CallContext& ctx) override;
    void dialog_button(const std::string& text_key, const std::string& function,
                       const script::CallContext& ctx) override;
    void open_dialog(const std::string& name, const script::CallContext& ctx) override;
    void remove_dialog(const script::CallContext& ctx) override;
    bool group_is_dead(int32_t group) override;
    bool block_selected(int selector, const script::CallContext& ctx) override;
    bool test_condition(const script::Operand& op, const script::CallContext& ctx) override;
    bool network_game() override { return false; }
    bool creature_position(const std::string& cpos, script::ScriptPosition& out) override;
    int32_t random() override;
    void world_record(const script::Record& rec, const script::CallContext& ctx) override;
    void typed_done(uint16_t op) override;

    // Szene (script_ops_actors.cpp): ein Bild Warteschlangen und Skriptbewegungen, vor der KI.
    void tick_scene(double dt);
    const SceneState& scene() const { return scene_; }
    bool cinema() const { return scene_.cinema; }
    // Kreatur der Kamera (SetFocus), nullptr: der Held.
    const Creature* focus_creature() const;
    // Dauer der Bewegung eines Platzes für den Typ in Sekunden, 0: das Modell hat ihn nicht.
    void set_clip_lookup(std::function<double(int32_t, int)> f) { clip_lookup_ = std::move(f); }
    std::vector<ParticleRequest> take_particles();
    std::vector<AutoSaveRequest> take_autosaves();
    bool take_hero_stop();  // SetCinemaMode hält den Helden an
    // Queued calls whose turn has come (tick_scene); the session runs them.
    std::vector<std::pair<std::string, script::CallContext>> take_calls();

    // Ergebnisse
    bool has_start() const { return start_found_; }
    CellPos start() const { return start_; }
    std::vector<MusicRequest> take_music();
    // Das letzte PlayMusic, auch wenn der Auftrag schon abgeholt ist (steht im Spielstand).
    const MusicRequest& music() const { return playing_; }
    std::vector<int> take_movies();  // Nummern wie MovieCue (engine/video/movie_table.h)
    bool take_leave_game();          // InfoPlayer 6 (end of the game): back to the main menu once the films are over
    bool campaign_over() const { return campaign_over_; }  // stays after take_leave_game
    std::vector<std::string> take_sounds();
    bool take_hero_teleport(CellPos& out);
    // Heimatpunkt des Helden, den SetNPCState "HERO" mit 4D setzt (gehört dem Kampf und steht in dessen Stand).
    void set_hero_home(CellPos* home) { hero_home_ = home; }
    // Seit dem letzten Abholen an den Helden gegebene Gegenstände (interact legt sie ab).
    std::vector<GivenItem> take_given_items();
    const std::map<int32_t, std::vector<std::pair<int32_t, std::string>>>& quest_log() const { return log_; }
    const std::map<int32_t, script::QuestEvent>& quest_states() const { return quest_states_; }
    int64_t gold() const { return gold_; }
    int64_t experience() const { return experience_; }
    const std::map<int, SpawnValues>& spawn_values() const { return spawn_values_; }
    const std::vector<GroupRule>& group_rules() const { return rules_; }
    void clear_group_rules() { rules_.clear(); }
    const HostStats& stats() const { return stats_; }
    // RejectQuest (126): der Spruch, den der Held zuletzt gesagt hat (Tonname), leer: keiner.
    const std::string& last_reject() const { return last_reject_; }

    // Spielstand (savegame.h): Zustand lesen und zurückspielen; Aufträge für Musik, Filme, Töne, Gegenstände und ein
    // anstehender Teleport des Helden gehören nicht dazu und werden verworfen. Die laufende Musik (music) gehört zum
    // Zustand.
    HostSnapshot snapshot() const;
    void restore(HostSnapshot s);

    // Zähler, Beute und Karte der Skripte (script_ops_items.cpp).
    ItemScripts& item_scripts() { return items_; }
    const ItemScripts& item_scripts() const { return items_; }
    // Ein Tod mit Töter zählt den Kreaturtyp (0x4AA630); die Funktion, wenn der Zähler damit voll ist, sonst leer.
    std::string count_kill(int32_t type);
    // Ein aufgehobener Gegenstand (0x4AAAE0): true, wenn ein Zähler ihn nimmt; function wie oben.
    bool count_collect(int32_t item, std::string& function);
    const ScriptDrop* drop_of(int32_t creature_type) const;
    std::vector<CountNotice> take_count_notices();
    // A line on the screen that comes from the rules, not from a script.
    void notify(const std::string& text_key);
    // Pools und Regionen (script_world.h), eigener Spielstandabschnitt neben HostSnapshot.
    const ScriptWorld& script_world() const { return world_; }
    void restore_script_world(ScriptWorld w) { world_ = std::move(w); }

private:
    ScriptWorld world_;
    void note_keep_type(const script::Record& r, uint32_t id);
    bool replace_spawn(const script::Record& r);
    void fill_replaced(const script::Record& r);
    bool fill_region(const script::Record& r);
    bool region_change(const script::Record& r);
    // Weitere Befehlsgruppen, je eine Datei (script_ops_*.cpp). true: mit Wirkung umgesetzt.
    bool ops_pools(const script::Record& r, const script::CallContext& ctx);   // Pools, Regionen, Quests
    bool ops_actors(const script::Record& r, const script::CallContext& ctx);  // Verhalten, Animation, Ton, Szene
    bool ops_items(const script::Record& r, const script::CallContext& ctx);   // Gegenstände, Belohnungen, Karte
    bool ops_quests(const script::Record& r, const script::CallContext& ctx);  // Questauswahl, Händler, Questbits
    Creature* named_creature(const std::vector<const std::string*>& names, size_t k, const script::CallContext& ctx);
    bool op_wait(const script::Record& r, const std::vector<const std::string*>& names, const script::CallContext& ctx);
    bool op_play_anim(const std::vector<const std::string*>& names, const std::vector<int32_t>& numbers,
                      const script::CallContext& ctx);
    bool op_act_obj(const script::Record& r, const std::vector<const std::string*>& names,
                    const script::CallContext& ctx);
    bool op_particles(const std::vector<const std::string*>& names, const std::vector<int32_t>& numbers);
    bool op_autosave(const script::Record& r);
    bool hero_qbit_record(const script::Record& r);
    bool reject_quest();
    void enqueue(Creature& c, SceneStep step);
    bool queue_object(const script::ObjectSpawn& s, const WorldObject& o);
    void place_object(WorldObject o, const std::string& contents, bool quest_item);
    bool step_done(Creature& c, SceneStep& step);
    void start_clip(Creature& c, int slot, int count);
    void morph(Creature& c, int32_t type);
    bool act_obj(const std::string& object, bool open);
    void fill_sector(const script::Record& r);
    bool may_fill(int sx, int sy);
    // SetNPCState (3) für die genannte Kreatur, SetGroupState (73) für jedes lebende Mitglied der Gruppe.
    void set_npc_state(const script::Record& r);
    void set_group_state(const script::Record& r);
    void apply_state(Creature& c, const script::Record& r, bool one);
    static void set_dialog(Creature& c, const script::Record& r, bool one);
    void set_hp(const script::Record& r, const script::CallContext& ctx);
    bool attack(const script::Record& r);
    bool cast_teleport(const script::Record& r);
    // Puts a creature to a point (units) at once, in a scene (anim mode) as a step of its queue.
    void put_creature(Creature& c, double ux, double uy, int floor);
    // Befehl an den Kampf: SetHP (percent), Attack (target) oder Abbruch für einen Laufbefehl; Kennung 0 ist der Held.
    struct FightOrder {
        enum class Kind : uint8_t { Health, Attack, BreakOff, Morph };
        Kind kind = Kind::Health;
        uint32_t creature = 0, target = 0;
        int percent = 0;
    };
    void order(const FightOrder& o);
    void make_group(const script::Record& r);
    int32_t free_group_number();  // 5000..10000, in keiner lebenden Kreatur vergeben
    std::vector<int32_t> fill_items(int32_t type, int level);
    void set_timer(const script::Record& r);
    void delete_timer(const script::Record& r);
    bool fill_cell(int sx, int sy, int& cx, int& cy);

    Population& pop_;
    ActorTypes& types_;
    CreatureBrain& brain_;
    Terrain& terrain_;
    const Hero* hero_ = nullptr;
    const double* clock_ = nullptr;
    std::vector<ScriptTimer> timers_;
    ScriptHooks* hooks_ = nullptr;
    Combat* combat_ = nullptr;
    Horses* horses_ = nullptr;
    KeptCreatures* kept_ = nullptr;
    events::Bus* events_ = nullptr;
    std::vector<FightOrder> orders_;
    Origin origin_ = Origin::Start;
    int sx_ = -1, sy_ = -1;
    uint32_t seed_ = 1;
    bool start_found_ = false;
    CellPos start_;
    bool hero_teleport_ = false;
    CellPos* hero_home_ = nullptr;
    std::vector<GivenItem> given_;
    CellPos hero_target_;
    std::vector<MusicRequest> music_;
    MusicRequest playing_;
    std::vector<int> movies_;
    bool leave_game_ = false;
    bool campaign_over_ = false;
    std::vector<std::string> sounds_;
    SceneState scene_;
    std::vector<std::pair<std::string, script::CallContext>> calls_;
    double scene_tick_ = 0;
    bool hero_stop_ = false;
    std::function<double(int32_t, int)> clip_lookup_;
    std::vector<ParticleRequest> particles_;
    std::vector<AutoSaveRequest> autosaves_;
    std::map<int32_t, std::vector<std::pair<int32_t, std::string>>> log_;
    std::map<int32_t, script::QuestEvent> quest_states_;
    std::map<int, SpawnValues> spawn_values_;  // y * 100 + x
    std::vector<GroupRule> rules_;
    int64_t gold_ = 0, experience_ = 0;
    HostStats stats_;
    ItemScripts items_;
    std::vector<CountNotice> notices_;
    uint32_t hero_class_ = 1;
    int difficulty_ = 0;
    size_t quest_templates_ = 0;
    std::vector<std::vector<uint32_t>> weapon_pools_;  // Pool 0 bis 254 (wea.bin hat 256 Listen)
    std::string last_reject_;
};

// Zustand des Sektorläufers für Spielstände (savegame.h): Mittelsektor, betretene und noch anstehende Sektoren
// (y * 100 + x) und die, deren Init-Funktion gelaufen ist.
struct RunnerSnapshot {
    int cx = -1000, cy = -1000;
    std::vector<int> active, pending, init_done;
    std::map<int, bool> regions;  // Regionen, deren Init gelaufen ist -> betreten (eigener Abschnitt REGN)
};

struct RunnerStats {
    uint64_t inits = 0, enters = 0, exits = 0, missing = 0;
    uint64_t removed = 0;
    uint64_t region_inits = 0, region_enters = 0, region_exits = 0;  // ausgeführte Funktionen
};

class SectorRunner {
public:
    SectorRunner(script::Interpreter& it, const script::ScriptTree& tree, GameScriptHost& host, Population& pop,
                 SectorStore& store);
    // Keeps the creatures of the fills while the hero is away; without it they are gone when he leaves.
    void set_kept(KeptCreatures* kept, Combat* combat, ActorTypes* types) {
        kept_ = kept;
        combat_ = combat;
        types_ = types;
    }

    // Sektor des Helden: die 3 x 3 darum gelten als betreten, Sektoren, die herausfallen, als verlassen.
    void set_center(int sx, int sy);
    // Mehrspieler (Host): weitere Mittelpunkte, die Sektoren der Helden der Spieler. Ein Sektor gilt als betreten,
    // solange er in einem der 3 x 3 liegt, und als verlassen, wenn er in keinem mehr liegt. Region und Enter der Region
    // folgen weiter nur dem Mittelpunkt von set_center.
    void set_extra_centers(std::vector<std::pair<int, int>> centers);
    bool is_active(int sx, int sy) const;
    // Ereignisbus der Sitzung (events/events.h): meldet das Betreten einer Region.
    void set_events(events::Bus* b) { events_ = b; }
    // Region eines Gebiets (Sektorbyte keyx +0x2C0, Tabelle 0x95CBFC), -1 außerhalb der Tabelle.
    static int region_of_area(int area);
    // Regionen, deren Init gelaufen ist, mit dem Zeichen "betreten" (Baum des Originals bei +0x350).
    const std::map<int, bool>& regions() const { return regions_; }
    // Führt anstehende Funktionen für geladene Sektoren aus (höchstens max je Aufruf, < 0 alle).
    // force: auch ungeladene (lädt sie über den SectorStore). Zahl der ausgeführten Sektoren.
    int pump(int max = -1, bool force = false);
    // Nur die Init-Funktionen eines Sektors und seiner Region, falls sie noch nicht liefen (Spielstand des Originals:
    // dort schon gelaufene Sektoren bekommen ihre Kreaturen, Türen und Flächen, ohne betreten zu werden).
    void run_init(int sx, int sy);
    bool idle() const { return pending_.empty(); }
    size_t pending() const { return pending_.size(); }
    const RunnerStats& stats() const { return stats_; }
    static std::string function_name(int sx, int sy, const char* what);

    RunnerSnapshot snapshot() const;
    // Setzt den Zustand ohne Funktionen auszuführen und ohne Objekte zu entfernen (Spielstand laden).
    void restore(const RunnerSnapshot& s);

private:
    // region_runner.cpp
    int region_at(int sx, int sy) const;  // -1 ohne Sektor
    void region_init(int sx, int sy);
    void region_enter();
    void region_exit();
    int run_region(int region, const char* what, Origin origin);

    script::Interpreter& it_;
    const script::ScriptTree& tree_;
    GameScriptHost& host_;
    Population& pop_;
    SectorStore& store_;
    void apply_centers();
    KeptCreatures* kept_ = nullptr;
    Combat* combat_ = nullptr;
    ActorTypes* types_ = nullptr;
    int cx_ = -1000, cy_ = -1000;
    std::vector<std::pair<int, int>> extra_;  // Mehrspieler: Sektoren der anderen Helden
    std::set<int> active_;                    // y * 100 + x
    std::vector<int> pending_;                // betreten, Funktionen stehen aus
    std::set<int> init_done_;
    std::map<int, bool> regions_;
    int region_ = -1;  // laufende Region (0x94E088), nicht im Spielstand
    events::Bus* events_ = nullptr;
    RunnerStats stats_;
};

}  // namespace sacred::game
