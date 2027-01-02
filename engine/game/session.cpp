#include "game/session.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>

#include "assets/vfs.h"
#include "game/animal_foes.h"
#include "game/arts.h"
#include "game/hero_character.h"
#include "game/horses.h"

#include "script/interpreter.h"
#include "script/script_tree.h"

namespace sacred::game {

GameSession::GameSession(const Vfs& vfs, const SessionConfig& cfg)
    : vfs_(vfs), cfg_(cfg), store_(vfs), terrain_(store_) {
    events_.set_paused(true);  // bis start_events()
}

GameSession::~GameSession() = default;

const char* GameSession::stage_name() const {
    switch (stage_) {
        case 0:
            return "Spieldaten";
        case 1:
            return "Held und Skriptbaum";
        case 2:
            return "Startskript";
        case 3:
            return "Startposition";
        case 4:
            return "Sektoren um den Start";
        case 5:
            return "Abschluss";
        default:
            return "fertig";
    }
}

float GameSession::progress() const {
    // Anteile nach gemessener Dauer (Seraphim, Entwicklungsrechner): Spieldaten und Sektoren überwiegen.
    static const float base[kStages + 1] = {0.0f, 0.30f, 0.40f, 0.55f, 0.60f, 0.97f, 1.0f};
    if (stage_ >= kStages) return 1.0f;
    float p = base[stage_];
    if (stage_ == 4 && sectors_total_ > 0 && runner_) {
        const float done = float(sectors_total_ - runner_->pending()) / float(sectors_total_);
        p += (base[5] - base[4]) * done;
    }
    return p;
}

void GameSession::set_hero_speed(double factor) {
    cfg_.hero_speed = factor;
    // Im Sattel gelten die Werte des Pferdes (Horses liest hero_speed beim Aufsitzen); zu Fuß gleich setzen.
    if (game_ && !(horses_ && horses_->riding()))
        game_->set_speeds(setup_.run_speed * factor, setup_.walk_speed * factor, setup_.clip_rate * factor);
}

bool GameSession::load_step() {
    const auto t0 = std::chrono::steady_clock::now();
    switch (stage_) {
        case 0:
            data_.reset(session_load_game_data(vfs_));
            ++stage_;
            break;
        case 1: {
            setup_ = make_hero_setup(*data_, cfg_.hero.hero_class, cfg_.hero.underworld);
            // Mehrspieler: Modell und Tempo der eigenen Klasse, Skriptbaum (Startpunkt, Kreaturen) der des Hosts.
            if (cfg_.hero.world_class != 0 && cfg_.hero.world_class != cfg_.hero.hero_class &&
                !setup_.script_tree.empty())
                setup_.script_tree = hero_script_tree(cfg_.hero.world_class, cfg_.hero.underworld);
            if (setup_.script_tree.empty())
                throw std::runtime_error("Unbekannte Heldenklasse " + std::to_string(cfg_.hero.hero_class));
            tree_ = std::make_unique<script::ScriptTree>(script::ScriptTree::load(vfs_, setup_.script_tree));
            if (cfg_.hero.hero_file.empty()) {
                character_ = std::make_unique<HeroCharacter>(*data_, cfg_.hero.hero_class, cfg_.hero.name);
            } else {
                const HeroTemplate saved = HeroTemplate::load(cfg_.hero.hero_file);
                if (saved.stats.hero_class != cfg_.hero.hero_class)
                    throw std::runtime_error("Heldendatei mit anderer Klasse: " + cfg_.hero.hero_file);
                character_ = std::make_unique<HeroCharacter>(*data_, saved, cfg_.hero.name);
            }
            character_->set_difficulty(rules::Difficulty(std::clamp(cfg_.hero.difficulty, 0, 4)));  // Setboni
            ++stage_;
            break;
        }
        case 2: {
            types_ = session_actor_types(*data_, setup_.game_speed);
            brain_ = std::make_unique<CreatureBrain>(terrain_, *types_, cfg_.seed);
            brain_->set_exe_search(cfg_.exe_path_search);
            host_ = std::make_unique<GameScriptHost>(pop_, *types_, *brain_, terrain_);
            host_->set_hooks(hooks_);
            HeroConfig hc;
            hc.run_speed = setup_.run_speed * cfg_.hero_speed;
            hc.walk_speed = setup_.walk_speed * cfg_.hero_speed;
            hc.clip_rate = setup_.clip_rate * cfg_.hero_speed;
            hc.stand_rate = setup_.game_speed;
            hc.exe_path_search = cfg_.exe_path_search;
            game_ = std::make_unique<Game>(terrain_, hc);
            host_->set_hero(&game_->hero());
            horses_ = std::make_unique<Horses>(*this);
            host_->set_horses(horses_.get());
            host_->set_clock(&clock_);
            host_->set_events(&events_);
            host_->set_hero_class(cfg_.hero.hero_class);
            host_->set_difficulty(cfg_.hero.difficulty);
            host_->set_quest_templates(script::scan_code(tree_->quest_pool()).per_op[118]);
            interp_ = std::make_unique<script::Interpreter>(*tree_, *host_);
            interp_->set_step_limit(cfg_.step_limit);
            host_->begin(Origin::Start);
            interp_->run_start_script();
            host_->begin(Origin::Script);
            start_creatures_ = pop_.count(Origin::Start, true);
            start_objects_ = pop_.count(Origin::Start, false);
            if (host_->has_start()) start_ = host_->start();
            ++stage_;
            break;
        }
        case 3: {
            game_->place_hero(start_);
            combat_ = std::make_unique<Combat>(*this, cfg_.seed);
            host_->set_hero_home(&combat_->home());
            host_->set_combat(combat_.get());
            runner_ = std::make_unique<SectorRunner>(*interp_, *tree_, *host_, pop_, store_);
            session_start_region_kills(region_kills_, *data_);
            region_kills_.set_forgets(cfg_.region_kills_forget);
            kept_.set_heals(cfg_.survivors_heal);
            host_->set_kept(&kept_);
            runner_->set_kept(&kept_, combat_.get(), types_.get());
            runner_->set_events(&events_);
            if (cfg_.sector_functions) {
                runner_->set_center(start_.x >> 6, start_.y >> 6);
                sectors_total_ = runner_->pending();
            }
            ++stage_;
            break;
        }
        case 4:
            // Ein Sektor je Schritt (lädt ihn und führt Init und Enter aus).
            if (!runner_->idle()) runner_->pump(1, true);
            if (runner_->idle()) ++stage_;
            break;
        case 5:
            pop_.compact();
            explore();
            ++stage_;
            break;
        default:
            break;
    }
    load_seconds_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return loaded();
}

void GameSession::set_hooks(ScriptHooks* hooks) {
    hooks_ = hooks;
    if (host_) host_->set_hooks(hooks);
}

void GameSession::load_all() {
    while (!load_step()) {
    }
}

void GameSession::run_pending_sectors() {
    if (runner_) runner_->pump(-1, true);
    pop_.compact();
}

void GameSession::update(double dt) {
    if (!loaded()) return;
    time_ += dt;
    const rules::CombatBlock& worn = character_->block();
    clock_ += dt * clock_speed(day_minute(), worn.day_speed, worn.night_speed);
    update_animal_foes(*this, worn.animals_are_foes);
    store_.tick();
    if (combat_ && combat_->arts().holds_hero()) game_->stop();  // the walk is lost before he moves
    game_->update(dt);
    CellPos tp;
    if (host_->take_hero_teleport(tp)) game_->place_hero(tp);
    const Hero& h = game_->hero();
    explore();
    if (cfg_.sector_functions) {
        runner_->set_center(h.cell_x() >> 6, h.cell_y() >> 6);
        // Sektorfunktionen erst für geladene Sektoren, höchstens zwei je Bild (keine Ruckler beim Laufen).
        runner_->pump(2, cfg_.sync_sectors);
    }
    // Warteschlangen der Skripte vor der KI (0x5396CC vor 0x53993D).
    host_->tick_scene(dt);
    for (const auto& call : host_->take_calls()) {
        host_->begin(Origin::Script);
        interp_->run_function(call.first, call.second);
    }
    if (host_->take_hero_stop()) game_->stop();
    brain_->update(pop_, h, dt);
    if (combat_) {
        combat_->update(dt);
        // Todes- und Sichtfunktionen mit der Kreatur als Zusammenhang (0x46BF40); eine Funktion einer Quest läuft nur,
        // solange diese eingerichtet ist.
        for (const Combat::ScriptCall& call : combat_->take_script_calls()) {
            host_->begin(Origin::Script);
            script::CallContext ctx;
            ctx.creature = call.creature;
            interp_->run_function(call.function, ctx);
            if (call.death) combat_->finish_death(call.creature);
        }
        heavy_steps_.update(*this);
    }
    horses_->update(dt);  // das Pferd unter dem Reiter, der Stall
    run_timers();
    publish_gold();
}

void GameSession::start_events() {
    events_.set_paused(false);
    gold_seen_ = character_ ? character_->inventory().gold() : 0;
}

// Gold ändert sich an vielen Stellen (Beute, Handel, Skripte, Todesgeld, Cheats): ein Vergleich je Bild meldet jede
// Quelle, ohne dass das Inventar den Bus kennt.
void GameSession::publish_gold() {
    if (events_.paused() || !character_) return;
    const uint32_t gold = character_->inventory().gold();
    if (gold == gold_seen_) return;
    const uint32_t before = gold_seen_;
    gold_seen_ = gold;
    events_.emit(events::GoldChanged{before, gold});
}

int GameSession::day_minute() const {
    return int((kNewClockMinutes + game_minutes(clock_)) % kMinutesPerDay);
}

void GameSession::explore() {
    const Hero& h = game_->hero();
    const SectorData* sector = store_.peek(h.cell_x() >> 6, h.cell_y() >> 6);
    const int minute = day_minute();
    StampKind kind = minute < 200 || minute > 1340 ? StampKind::Night : StampKind::Day;  // 22:20 bis 03:20
    if (sector && sector->ls.sector.dungeon) kind = StampKind::Dungeon;
    explored_.visit(h.cell_x(), h.cell_y(), kind);
}

void GameSession::run_timers() {
    // Die Exe sieht die Zeitgeber an jeder vollendeten Minute der Uhr an (0x416F00), außer an der, mit der ein Tag
    // endet (0x416FD3 kehrt vorher zurück).
    const int64_t now = game_minutes(clock_);
    if (now == timer_minute_) return;
    timer_minute_ = now;
    if ((kNewClockMinutes + now) % kMinutesPerDay == 0) return;
    ScriptTimer t;
    while (host_->due_timer(now, t)) {
        // Die Funktion läuft nicht, wenn ihre Quest erledigt ist (0x417151); der Zeitgeber geht trotzdem.
        const script::Vectoren& v = tree_->vectoren();
        const int f = v.find_function(interp_->expand(t.function));
        const int32_t quest = f > 0 ? v.functions[size_t(f)].quest : -1;
        if (f > 0 && !(quest >= 0 && (interp_->quest_flags(quest) & script::kQuestFinished))) {
            host_->begin(Origin::Script);
            interp_->run_function(f);
        }
        host_->remove_timers(t.id);
    }
}

}  // namespace sacred::game
