// Skriptbefehle: Verhalten der Kreaturen, Animation, Ton und Szene (docs/module-script.md "Verhalten, Animation,
// Ton und Szene"). Quellen: OpenSacred docs/re/netscript.md "The anim mode and the creatures' queues" und "The other
// kinds, the waits and the cinema", docs/re/saves.md "When it saves" (dort am Code der GOG-Exe gelesen), SetFocus
// (0x49DAF0, 0x619055) und die Tags von AutoSave (0x4AC740) hier selbst gelesen.
#include <algorithm>
#include <cctype>
#include <cmath>

#include "game/combat.h"
#include "game/script_host.h"
#include "game/sector_store.h"
#include "game/terrain.h"
#include "gamedata/sound_names.h"

namespace sacred::game {
namespace {

using script::Operand;
using script::Record;

constexpr double kSceneTick = 0.1;         // ein Schritt je Kreatur und Welttakt (0x5375C0)
constexpr size_t kQueueLimit = 500;        // eine längere Schlange wird geleert
constexpr double kArrive = 40.0;           // Weg zu Ende: so nah entlang jeder Achse
constexpr int kWalkOrders = 5;             // so oft ohne Fortschritt befohlen, dann fällt der Weg weg
constexpr uint32_t kNobody = 0xFFFFFFFFu;  // Wait auf eine Kreatur, die es nicht gibt
constexpr int32_t kShaddar = 700;          // nur er spielt PlayAnim außerhalb des Anim-Modus (0x52E8AB)

bool is_hero(const std::string& s) {
    static const char kHero[] = "hero";
    if (s.size() != 4) return false;
    for (size_t i = 0; i < 4; ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) != kHero[i]) return false;
    return true;
}

Creature* by_id(Population& pop, uint32_t id) {
    for (Creature& c : pop.creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

void halt(Creature& c) {
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    c.scripted = false;
}

}  // namespace

// DLGNPC ist die Kreatur der laufenden Funktion; "hero" findet hier niemanden (der Held hat keine Schlange).
Creature* GameScriptHost::named_creature(const std::vector<const std::string*>& names, size_t k,
                                         const script::CallContext& ctx) {
    if (k >= names.size()) return nullptr;
    if (*names[k] == "DLGNPC") return ctx.creature ? by_id(pop_, ctx.creature) : nullptr;
    return pop_.find_creature(*names[k]);
}

bool GameScriptHost::ops_actors(const Record& r, const script::CallContext& ctx) {
    std::vector<const std::string*> names;
    std::vector<int32_t> numbers;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x01) names.push_back(&o.s);
        if (o.tag == 0x0B && !o.named) numbers.push_back(o.v[0]);
    }
    switch (r.op) {
        case 70: {  // SetFocus: Kamera auf eine Kreatur oder zurück zum Helden
            if (names.empty()) return false;
            if (is_hero(*names.back())) {
                scene_.focus = 0;
                return true;
            }
            const Creature* c = pop_.find_creature(*names.back());
            if (!c) return false;
            scene_.focus = c->id;
            return true;
        }
        case 79: {  // Morph: 01 Kreatur, 02 neuer Typ
            const Operand* t = r.find(0x02);
            Creature* c = named_creature(names, 0, ctx);
            if (!c || !t || t->v[0] <= 0) return false;
            if (scene_.anim) {
                SceneStep s;
                s.kind = SceneStep::Kind::Morph;
                s.value = t->v[0];
                enqueue(*c, s);
            } else {
                morph(*c, t->v[0]);
            }
            return true;
        }
        case 88:  // SetAnimMode
            scene_.anim = true;
            return true;
        case 134:  // SetCinemaMode
            scene_.anim = true;
            scene_.cinema = true;
            hero_stop_ = true;
            return true;
        case 89: {  // SetPlayMode: beide Modi sofort aus, die Schlangen laufen weiter
            const bool on = scene_.anim || scene_.cinema;
            scene_.anim = false;
            scene_.cinema = false;
            return on;
        }
        case 90:  // Wait
            return op_wait(r, names, ctx);
        case 91:  // PlayAnim
            return op_play_anim(names, numbers, ctx);
        case 93:  // ActObj
            return op_act_obj(r, names, ctx);
        case 99:  // Partikel
            return op_particles(names, numbers);
        case 121:  // AutoSave
            return op_autosave(r);
        default:
            return false;
    }
}

// Wait: 01 Schlange, 01 andere, 58..5F Bedingung; außerhalb des Modus ohne Wirkung
bool GameScriptHost::op_wait(const Record& r, const std::vector<const std::string*>& names,
                             const script::CallContext& ctx) {
    Creature* c = named_creature(names, 0, ctx);
    if (!scene_.anim || !c) return false;
    SceneStep s;
    s.kind = SceneStep::Kind::Wait;
    for (const Operand& o : r.operands) {
        if (o.tag < 0x58 || o.tag > 0x5F) continue;
        s.value = o.tag;
        if (o.tag == 0x5F) {  // Zahl > 0 Sekunden, < 0 Hundertstel; die Frist läuft ab dem Datensatz
            if (o.named) return false;
            s.x = scene_.time + (o.v[0] > 0 ? double(o.v[0]) : -double(o.v[0]) / 100.0);
        }
    }
    if (!s.value || s.value == 0x5D || s.value == 0x5E) return false;  // Variablenbits: in keinem Wait
    if (names.size() > 1 && !is_hero(*names[1])) {
        const Creature* other = named_creature(names, 1, ctx);
        s.other = other ? other->id : kNobody;
    }
    enqueue(*c, s);
    return true;
}

// PlayAnim: 01 Kreatur, 0B Platz, 0B Anzahl
bool GameScriptHost::op_play_anim(const std::vector<const std::string*>& names, const std::vector<int32_t>& numbers,
                                  const script::CallContext& ctx) {
    Creature* c = named_creature(names, 0, ctx);
    if (!c || numbers.empty() || numbers[0] <= 0) return false;
    if (numbers[0] == 255) return false;  // Tragen (nimm_vilya) fehlt
    if (scene_.anim) {
        SceneStep s;
        s.kind = SceneStep::Kind::Clip;
        s.value = numbers[0];
        enqueue(*c, s);
        return true;
    }
    if (c->type != kShaddar) return false;
    start_clip(*c, numbers[0], numbers.size() > 1 ? numbers[1] : 1);
    return c->scripted_clip != 0;
}

// ActObj: 01 Kreatur, 01 Objekt; die letzte Marke öffnet oder schließt
bool GameScriptHost::op_act_obj(const Record& r, const std::vector<const std::string*>& names,
                                const script::CallContext& ctx) {
    if (names.size() < 2) return false;
    Creature* c = named_creature(names, 0, ctx);
    if (!c && !is_hero(*names[0])) return false;
    if (!pop_.find_object(*names[1])) return false;
    bool open = true;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x07 || o.tag == 0x0F || o.tag == 0x26 || o.tag == 0x2D) open = true;
        if (o.tag == 0x06 || o.tag == 0x10 || o.tag == 0x27 || o.tag == 0x2C) open = false;
    }
    if (scene_.anim && c) {
        SceneStep s;
        s.kind = SceneStep::Kind::ActObj;
        s.value = open ? 1 : 0;
        s.text = *names[1];
        enqueue(*c, s);
        return true;
    }
    return act_obj(*names[1], open);
}

// Partikel (0x4A8BB0): gesammelt, gezeichnet wird in scene/particles.h
bool GameScriptHost::op_particles(const std::vector<const std::string*>& names, const std::vector<int32_t>& numbers) {
    ParticleRequest p;
    if (!names.empty()) p.name = *names[0];
    if (names.size() > 1) p.second = *names[1];
    for (size_t i = 0; i < numbers.size() && i < 5; ++i) p.n[i] = numbers[i];
    p.count = int(numbers.size());
    // Kraftquelle der Statuen (0x4A9502 bis 0x4A9645): genau zwei Zahlen und kein erster Name ([esp+0x78], der
    // Platz der Kennung des ersten Namens, bleibt -1; mit Namen laufen die anderen Zweige). Der Held steht
    // still (0x54E6D0) und ist wieder ganz bei Kräften; die Wirkung 33 des Originals (n0, n1 Sekunden) braucht
    // die Werte der Kampfkünste und bleibt offen (docs/module-game.md "Partikel").
    p.statue = p.count == 2 && p.name.empty() && p.second.empty();
    // Gebaut sind die Statuen und die Varianten 1, 2, 4 und 10 mit mindestens drei Zahlen; -2 an erster Stelle
    // (Zauberblick), die Namen am zweiten Platz und die übrigen Varianten bleiben offen.
    const int variant = p.count >= 3 ? p.n[3] : 0;
    const bool made = p.statue || (p.count >= 3 && p.second.empty() && p.n[0] != -2 &&
                                   (variant == 1 || variant == 2 || variant == 4 || variant == 10));
    if (p.statue) {
        FightOrder heal;
        heal.kind = FightOrder::Kind::Health;
        heal.creature = 0;
        heal.percent = 100;
        order(heal);
        hero_stop_ = true;
    }
    if (particles_.size() >= 256) particles_.erase(particles_.begin());
    particles_.push_back(std::move(p));
    return made;
}

// AutoSave: das letzte 16, 1D oder 1E; ein 01 zählt nicht (0x4AC781)
bool GameScriptHost::op_autosave(const Record& r) {
    AutoSaveRequest a;
    for (const Operand& o : r.operands)
        if (o.tag == 0x16 || o.tag == 0x1D || o.tag == 0x1E) {
            a.key = o.s;
            a.number = o.s.empty() ? o.v[0] : 0;
        }
    if (a.key.empty() && !a.number) return false;
    if (autosaves_.size() < 8) autosaves_.push_back(std::move(a));
    return true;
}

bool GameScriptHost::queue_sound(const std::string& name, const std::string& who, const script::CallContext&) {
    if (!scene_.anim) return false;
    Creature* c = pop_.find_creature(who);
    if (!c) return false;  // auch "hero": der Held hat keine Schlange, der Ton kommt sofort
    SceneStep s;
    s.kind = SceneStep::Kind::Sound;
    s.text = name;
    enqueue(*c, s);
    ++stats_.sounds;
    return true;
}

bool GameScriptHost::queue_call(const std::string& function, const std::string& who, const script::CallContext& ctx) {
    if (!scene_.anim) return false;
    Creature* c = who == "DLGNPC" ? by_id(pop_, ctx.creature) : pop_.find_creature(who);
    if (!c) return false;  // without the creature it runs at once
    SceneStep s;
    s.kind = SceneStep::Kind::Call;
    s.value = ctx.quest;
    s.other = ctx.creature;
    s.text = function;
    enqueue(*c, s);
    return true;
}

std::vector<std::pair<std::string, script::CallContext>> GameScriptHost::take_calls() {
    std::vector<std::pair<std::string, script::CallContext>> r;
    r.swap(calls_);
    return r;
}

void GameScriptHost::enqueue(Creature& c, SceneStep step) {
    std::vector<SceneStep>& q = scene_.queues[c.id];
    if (q.size() >= kQueueLimit) q.clear();
    q.push_back(std::move(step));
    c.queued = true;
}

void GameScriptHost::start_clip(Creature& c, int slot, int count) {
    const double len = clip_lookup_ ? clip_lookup_(c.type, slot) : 1.5;  // ohne Darstellung eine feste Dauer
    if (len <= 0) return;
    halt(c);
    c.goto_pending = false;
    c.scripted_clip = slot;
    c.scripted_clip_time = 0;
    c.scripted_clip_length = len * (std::max)(1, count);
}

void GameScriptHost::morph(Creature& c, int32_t type) {
    // 0x464170: dasselbe Objekt mit neuem Typ; Name, Ort, Gruppe, Dialog, Funktionen und Ausrüstung bleiben. Die
    // Werte entstehen neu (0x586C00: Stufe, volles Leben).
    c.type = type;
    c.level = 0;
    c.scripted_clip = 0;
    FightOrder o;
    o.kind = FightOrder::Kind::Morph;
    o.creature = c.id;
    order(o);
}

bool GameScriptHost::act_obj(const std::string& object, bool open) {
    // Wirkt auf den Auslöser des Objekts wie SetObjState (2): Öffnen entsperrt und öffnet.
    if (!hooks_) return false;
    Record r;
    r.op = 2;
    const auto add = [&r](uint8_t tag, const std::string& s) {
        Operand o;
        o.tag = tag;
        o.s = s;
        r.operands.push_back(std::move(o));
    };
    add(0x01, object);
    if (open) {
        add(0x07, std::string());
        add(0x0F, std::string());
    } else {
        add(0x10, std::string());
    }
    return hooks_->hook_world_record(r, script::CallContext());
}

bool GameScriptHost::step_done(Creature& c, SceneStep& p) {
    switch (p.kind) {
        case SceneStep::Kind::Walk: {
            if (c.dead) return true;
            if (c.fighting) return false;
            c.scripted_clip = 0;
            // Ohne Ebene im Datensatz gilt die, auf der die Kreatur losgeht. Das Original nimmt die beim Datensatz
            // (0x49E210) und verliert so den zweiten Weg der Novizin nach ihrem Teleport (eigene Abweichung).
            if (p.floor < 0) p.floor = c.floor;
            if (!c.moving() && c.floor == p.floor && std::fabs(c.x - p.x) < kArrive && std::fabs(c.y - p.y) < kArrive)
                return true;
            const SectorStore& store = terrain_.store();
            const bool loaded = store.loaded(c.sector_x(), c.sector_y()) &&
                                store.loaded(unit_to_cell(p.x) >> 6, unit_to_cell(p.y) >> 6);
            if (loaded && (c.moving() || c.goto_pending)) return false;
            if (loaded) {
                if (p.tries > 0 && (c.x != p.from_x || c.y != p.from_y)) p.tries = 0;
                if (p.tries == 0) {
                    p.from_x = c.x;
                    p.from_y = c.y;
                }
                if (++p.tries > kWalkOrders) return true;
            }
            c.goto_pending = true;
            c.goto_x = p.x;
            c.goto_y = p.y;
            c.goto_floor = p.floor;
            // Fern vom Helden holt die KI den Weg später nach; die Schlange wartet nicht darauf (eigene Festlegung).
            return !loaded;
        }
        case SceneStep::Kind::Teleport:
            brain_.place(c, p.x, p.y, p.floor);
            c.goto_pending = false;
            return true;
        case SceneStep::Kind::Clip:
            if (c.scripted_clip) return false;  // ein zweiter Clip wartet, ein Weg danach nicht
            start_clip(c, p.value, 1);          // eingereiht spielt er einmal
            return true;
        case SceneStep::Kind::Wait: {
            if (p.value == 0x5F) return scene_.time >= p.x;
            bool done = !scene_.anim;  // 58
            if (p.value != 0x58) {
                bool lives = true, fights = false, idle = true;
                if (p.other == 0) {
                    if (combat_) {
                        lives = !combat_->hero_dead();
                        const HeroFight::Phase ph = combat_->hero().phase;
                        fights = ph == HeroFight::Phase::Approach || ph == HeroFight::Phase::Strike;
                    }
                    idle = !fights && (!hero_ || hero_->gait == Gait::Stand);
                } else {
                    const Creature* o = by_id(pop_, p.other);
                    if (!o) return true;
                    lives = !o->dead;
                    fights = o->fighting && !o->dead;
                    idle = !o->moving() && !o->goto_pending && !fights && !o->scripted_clip;
                }
                done = p.value == 0x59 ? !fights : p.value == 0x5A ? !lives : p.value == 0x5B ? !idle : idle;
            }
            if (!done && c.moving()) halt(c);  // die wartende Kreatur steht
            return done;
        }
        case SceneStep::Kind::ActObj:
            act_obj(p.text, p.value != 0);
            return true;
        case SceneStep::Kind::Morph:
            morph(c, p.value);
            return true;
        case SceneStep::Kind::Object: {
            WorldObject o;
            o.name = p.text;
            o.type = p.value;
            o.origin = Origin::Script;
            o.has_point = p.other != 0;
            if (o.has_point) {
                o.px = p.x;
                o.py = p.y;
            }
            o.cx = unit_to_cell(p.x);
            o.cy = unit_to_cell(p.y);
            o.x = cell_center_units(o.cx);
            o.y = cell_center_units(o.cy);
            o.floor = p.floor;
            o.heading = p.from_x;
            place_object(std::move(o), std::string(), false);
            return true;
        }
        case SceneStep::Kind::Call: {
            script::CallContext ctx;
            ctx.quest = p.value;
            ctx.creature = p.other;
            calls_.emplace_back(p.text, ctx);
            return true;
        }
        case SceneStep::Kind::Sound:
            sounds_.push_back(p.text);
            if (script_sound_id(p.text)) ++stats_.handled_ops[104];
            return true;
    }
    return true;  // unbekannte Art aus einem Spielstand
}

void GameScriptHost::tick_scene(double dt) {
    scene_.time += dt;
    for (Creature& c : pop_.creatures()) {
        if (!c.scripted_clip) continue;
        c.scripted_clip_time += dt;
        if (c.scripted_clip_time >= c.scripted_clip_length) c.scripted_clip = 0;
    }
    scene_tick_ += dt;
    if (scene_tick_ < kSceneTick) return;
    scene_tick_ = std::fmod(scene_tick_, kSceneTick);
    std::vector<uint32_t> ids;
    ids.reserve(scene_.queues.size());
    for (const auto& q : scene_.queues) ids.push_back(q.first);
    for (uint32_t id : ids) {
        Creature* c = by_id(pop_, id);
        if (c && !scene_.queues[id].empty()) {
            SceneStep step = scene_.queues[id].front();
            const bool done = step_done(*c, step);
            std::vector<SceneStep>& q = scene_.queues[id];
            if (q.empty()) continue;
            if (done)
                q.erase(q.begin());
            else
                q.front() = std::move(step);
        }
        // Mit der Kreatur geht auch ihre Schlange.
        if (!c || scene_.queues[id].empty()) {
            if (c) c->queued = false;
            scene_.queues.erase(id);
        }
    }
}

const Creature* GameScriptHost::focus_creature() const {
    if (!scene_.focus) return nullptr;
    for (const Creature& c : static_cast<const Population&>(pop_).creatures())
        if (c.id == scene_.focus && !c.gone) return &c;
    return nullptr;
}

std::vector<ParticleRequest> GameScriptHost::take_particles() {
    std::vector<ParticleRequest> r;
    r.swap(particles_);
    return r;
}

std::vector<AutoSaveRequest> GameScriptHost::take_autosaves() {
    std::vector<AutoSaveRequest> r;
    r.swap(autosaves_);
    return r;
}

bool GameScriptHost::take_hero_stop() {
    const bool r = hero_stop_;
    hero_stop_ = false;
    return r;
}

}  // namespace sacred::game
