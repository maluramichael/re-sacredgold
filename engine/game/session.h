#pragma once
// Eine laufende Spielsitzung ohne Fenster (Paket flow): Spieldaten, Held der gewählten Klasse an der Startzelle
// seines Skriptbaums, Interpreter mit Skript-Host, Spielobjekte, Sektorfunktionen um den Helden, Kreaturen-KI.
// Laden in Schritten (load_step), damit der Ladebildschirm echten Fortschritt zeigt; danach update(dt) je Bild.
// Deterministisch bei gleichem Seed und gleichen Befehlen. Ohne Windows-Header, ohne Renderer.
//
// Ablauf beim Laden (Reihenfolge wie im Original, soweit bekannt: OpenSacred docs/re/netscript.md "Quests",
// docs/re/spawning.md "The sectors' functions"):
//   1. Spieldaten (Texte, Items.pak, Creature.pak, Balance.bin ...),
//   2. Held aus Vorlage und Klasse, Skriptbaum laden,
//   3. Startskript und QuestCode ausführen (Startposition, 464 Kreaturen und 2.005 Objekte beim Seraphim),
//   4. Held an die Startzelle, die 3 x 3 Sektoren darum laden und ihre Init- und Enter-Funktionen ausführen.
#include <cstdint>
#include <memory>
#include <string>

#include "events/events.h"
#include "game/achievements.h"
#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/clock.h"
#include "game/combat.h"
#include "game/explored_map.h"
#include "game/game.h"
#include "game/heavy_steps.h"
#include "game/kept_creatures.h"
#include "game/region_kills.h"
#include "game/screen_shake.h"
#include "game/script_host.h"
#include "game/sector_store.h"
#include "game/session_data.h"
#include "game/start.h"
#include "game/terrain.h"

namespace sacred {
class Vfs;
struct GameData;
namespace script {
class ScriptTree;
class Interpreter;
}  // namespace script
}  // namespace sacred

namespace sacred::game {

class HeroCharacter;
class Horses;

struct HeroChoice {
    uint32_t hero_class = 1;  // 1 Seraphim ... 9 Dämonin (Creature.pak-Kennung)
    int difficulty = 0;       // 0 Bronze, 1 Silber ...
    std::string name;
    bool underworld = false;  // Unterwelt-Feldzug (Addon-Bäume)
    // Neues Spiel mit einem Helden aus einer Datei (save/heroNN.pax, Charakterliste); leer: Vorlage der Klasse.
    // Ein Spielstand trägt den Helden selbst und braucht die Datei nicht.
    std::string hero_file;
    // Mehrspieler (Paket net): Klasse, deren Skriptbaum Startpunkt und Welt setzt (die des Hosts); 0 = die eigene.
    uint32_t world_class = 0;
};

struct SessionConfig {
    HeroChoice hero;
    uint32_t seed = 1;
    bool sector_functions = true;      // Init/Enter der Sektoren um den Helden
    bool exe_path_search = false;      // Original-Modus: Wegsuche der Exe statt A* (game/path.h)
    bool survivors_heal = false;       // original mode: kept creatures come back unhurt (game/kept_creatures.h)
    bool region_kills_forget = false;  // original mode: a save does not hold the counters (game/region_kills.h)
    // Sektorfunktionen laden ihren Sektor selbst, statt auf den Lader der Darstellung zu warten: dann hängt der
    // Ablauf nur an Befehlen und Seed, nicht an der Uhr (Autopilot, flow/autopilot.h).
    bool sync_sectors = false;
    uint64_t step_limit = 2000000;
    double hero_speed = 1.0;  // Cheat (-cheat-speed): Faktor auf Lauf, Gang und deren Bewegung
};

class GameSession {
public:
    GameSession(const Vfs& vfs, const SessionConfig& cfg);
    ~GameSession();
    GameSession(const GameSession&) = delete;
    GameSession& operator=(const GameSession&) = delete;

    // Ein Ladeschritt; true, wenn alles geladen ist. Wirft std::runtime_error mit deutscher Meldung.
    bool load_step();
    // Alle Schritte auf einmal (Tests).
    void load_all();
    bool loaded() const { return stage_ == kStages; }
    float progress() const;
    const char* stage_name() const;

    // Ein Bild Spielzeit (Held, Kreaturen, Sektorfunktionen der Sektoren, die geladen sind).
    void update(double dt);
    // Sektorfunktionen sofort für alle anstehenden Sektoren (lädt sie, für Tests).
    void run_pending_sectors();
    // Erweiterung Paket interact: Empfänger für Dialog-, Auslöser- und Behälterbefehle des Skript-Hosts. Vor dem
    // ersten load_step anhängen, damit er schon das Startskript sieht; später angehängt gilt er ab dann.
    void set_hooks(ScriptHooks* hooks);
    ScriptHooks* hooks() const { return hooks_; }

    const SessionConfig& config() const { return cfg_; }
    const HeroSetup& hero_setup() const { return setup_; }
    CellPos start_cell() const { return start_; }
    double load_seconds() const { return load_seconds_; }

    const GameData& data() const { return *data_; }
    const Vfs& vfs() const { return vfs_; }
    SectorStore& store() { return store_; }
    const SectorStore& store() const { return store_; }
    Terrain& terrain() { return terrain_; }
    Game& game() { return *game_; }
    const Game& game() const { return *game_; }
    Population& population() { return pop_; }
    const Population& population() const { return pop_; }
    ActorTypes& types() { return *types_; }
    CreatureBrain& brain() { return *brain_; }
    const CreatureBrain& brain() const { return *brain_; }
    GameScriptHost& host() { return *host_; }
    const GameScriptHost& host() const { return *host_; }
    SectorRunner& sectors() { return *runner_; }
    const SectorRunner& sectors() const { return *runner_; }
    KeptCreatures& kept() { return kept_; }
    const KeptCreatures& kept() const { return kept_; }
    RegionKills& region_kills() { return region_kills_; }
    const RegionKills& region_kills() const { return region_kills_; }
    // Kampf (docs/module-combat.md), nach dem Laden vorhanden. Beute legt das Paket interact auf den Boden
    // (Combat::take_drops, Interaction::update).
    Combat& combat() { return *combat_; }
    const Combat& combat() const { return *combat_; }
    bool has_combat() const { return combat_ != nullptr; }
    script::Interpreter& interpreter() { return *interp_; }
    const script::Interpreter& interpreter() const { return *interp_; }
    const script::ScriptTree& tree() const { return *tree_; }
    double time() const { return time_; }
    int day_minute() const;  // Uhrzeit der Welt, 0 bis 1439
    // Spielstand laden (game/savegame.h): setzt die Spielzeit.
    void restore_time(double t) {
        time_ = t;
        restore_clock(t);
    }
    // Seconds on the clock of the world. They part from time() while a piece slows the day or the night.
    double clock() const { return clock_; }
    void restore_clock(double t) {
        clock_ = t;
        timer_minute_ = game_minutes(t);
    }
    // Der Held mit Werten, Inventar und Ausrüstung (hero_character.h, Paket hud), ab Ladeschritt 1.
    HeroCharacter& character() { return *character_; }
    const HeroCharacter& character() const { return *character_; }
    bool has_character() const { return character_ != nullptr; }
    // Pferde des Helden (horses.h), ab Ladeschritt 2.
    Horses& horses() { return *horses_; }
    const Horses& horses() const { return *horses_; }
    bool has_horses() const { return horses_ != nullptr; }
    // Aufgedeckte Karte, Nadel und Marken (explored_map.h); update() deckt um den Helden auf.
    ExploredMap& explored() { return explored_; }
    const ExploredMap& explored() const { return explored_; }

    // Quake and jolt of the screen; the shell lets it run and moves the camera by it.
    ScreenShake& shake() { return shake_; }

    // Anzahl der Objekte des Startskripts nach dem Laden (für Tests und Log).
    size_t start_creatures() const { return start_creatures_; }
    size_t start_objects() const { return start_objects_; }

    // Cheat-Marke (#3747, game/cheat_actions.h): in dieser Sitzung wurde ein Cheat benutzt. Klebt, steht als eigener,
    // freiwilliger Abschnitt im Spielstand (interact/interact_save.h) und lässt spätere Erfolge die Partie übergehen.
    bool cheated() const { return cheated_; }
    void mark_cheated() { cheated_ = true; }
    // Ereignisbus der Sitzung (events/events.h) und die Erfolge darauf (game/achievements.h, Karte #3344). Der Bus
    // nimmt nichts an, bis start_events() lief: Laden, Startskript und die Sektoren des Starts melden nichts, ein
    // Spielstand zählt nicht als Zuwachs. Ohne Abonnent tut emit nichts (der Beweislauf des Autopiloten bleibt gleich).
    events::Bus& events() { return events_; }
    Achievements& achievements() { return achievements_; }
    const Achievements& achievements() const { return achievements_; }
    // Ab jetzt laufen die Ereignisse (nach dem Laden): setzt auch den Goldstand, ab dem Änderungen gemeldet werden.
    void start_events();
    // Tempofaktor zur Laufzeit (Reiter Cheats des internen Menüs); im Sattel gilt er erst beim nächsten Aufsitzen.
    void set_hero_speed(double factor);

private:
    static constexpr int kStages = 6;
    events::Bus events_;  // vor achievements_: der Zähler meldet sich dort an
    Achievements achievements_{events_};
    uint32_t gold_seen_ = 0;
    void publish_gold();
    const Vfs& vfs_;
    SessionConfig cfg_;
    int stage_ = 0;
    double load_seconds_ = 0;
    std::unique_ptr<GameData, GameDataDeleter> data_;
    SectorStore store_;
    Terrain terrain_;
    HeroSetup setup_;
    std::unique_ptr<script::ScriptTree> tree_;
    std::unique_ptr<ActorTypes> types_;
    Population pop_;
    KeptCreatures kept_;
    RegionKills region_kills_;
    std::unique_ptr<CreatureBrain> brain_;
    std::unique_ptr<GameScriptHost> host_;
    std::unique_ptr<script::Interpreter> interp_;
    std::unique_ptr<SectorRunner> runner_;
    std::unique_ptr<Game> game_;
    std::unique_ptr<HeroCharacter> character_;
    std::unique_ptr<Combat> combat_;  // nach character_: wird vor ihm freigegeben
    std::unique_ptr<Horses> horses_;
    CellPos start_{3236, 2511, 1};
    size_t start_creatures_ = 0, start_objects_ = 0;
    size_t sectors_total_ = 0;
    double time_ = 0, clock_ = 0;  // clock_: see clock()
    int64_t timer_minute_ = 0;     // zuletzt geprüfte Spielminute der Zeitgeber
    void run_timers();
    ExploredMap explored_;
    ScreenShake shake_;
    HeavySteps heavy_steps_;
    void explore();
    ScriptHooks* hooks_ = nullptr;
    bool cheated_ = false;
};

}  // namespace sacred::game
