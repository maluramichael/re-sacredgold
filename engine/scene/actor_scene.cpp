#include "scene/actor_scene.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>
#include <string>

#include "game/arts.h"
#include "game/coords.h"
#include "game/horses.h"
#include "gamedata/gamedata.h"
#include "model/equipment.h"
#include "model/render.h"
#include "rules/item_rules.h"
#include "rules/types.h"
#include "scene/health_ring.h"
#include "scene/riding.h"

namespace sacred::scene {
namespace {

// OpenSacred docs/re/drawing.md "Buildings: masks and layers" (dort am Code gelesen, 0x62BAD0, 0x416570): die
// Objekte der Ebene 0 zeichnet das Original immer; die eines Stockwerks n eines Gebäudes nur, wenn der Zustand des
// Gebäudes (ein Bit) die Ebene n zeigt (Index des niedrigsten Bits), oder bei einem offenen Gebäude (Flag 0x400)
// immer. So bleiben Novizen und Möbel in der Kapelle verborgen, solange der Held draußen ist.
bool layer_shown(game::GameSession& s, int cx, int cy, int floor) {
    if (floor <= 0) return true;
    const game::BuildingRef b = s.terrain().building(cx, cy);
    if (!b.valid) return true;
    if (b.flags & 0x400u) return true;
    const uint16_t state = s.game().building_state(b.index);
    int layer = 0;
    while (layer < 16 && !(state & (1u << layer))) ++layer;
    return layer == floor;
}

bool on_screen(const game::View& v, double wx, double wy, double margin) {
    const double sx = v.screen_x(wx), sy = v.screen_y(wy);
    return sx > -margin && sy > -margin && sx < v.width + margin && sy < v.height + margin * 2;
}

// Schatten eines Modells (0x44B230): Kreaturen auf dem Boden die Gestalt (0x406FF0), auf einem Stockwerk eines
// Gebäudes die weichen Punkte (Zweig 0x44B71B nach 0x44B776, 0x407960); Behälter der Kategorie 4 immer die Gestalt
// (cChest3D, 0x5C97B0).
enum class Shadow : uint8_t { None, Shape, Dots };

float light_share(const game::ActorType& t) {
    return t.category == 3 ? SceneModel::kShareFigure : SceneModel::kShareThing;
}

Shadow creature_shadow(const game::ActorType& t, int floor) {
    if (t.no_shadow) return Shadow::None;
    return floor > 0 ? Shadow::Dots : Shadow::Shape;
}

// Punkt einer Figur für durchsichtige Bäume: Mitte ihres Rahmens (0x44CF20, 0x6315F0). Für die Größe 20 x 170 der
// meisten Typen liegt sie 0,859 * (170 - 170 / 6) / 2 = 60,8 Pixel über den Füßen (Zoom 1); die Typen mit eigener
// Größe (Tabelle in 0x428850) nehmen hier denselben Wert (offen).
constexpr double kFadePointUp = 60.8;

// Fußpunkt in Weltpixeln (Höhe 0). Die Lage der Kreaturen ist im Original in ganzen Welteinheiten (game/coords.h).
void foot_point(double ux, double uy, double& fx, double& fy) {
    fx = game::units_to_px_x(std::floor(ux), std::floor(uy));
    fy = game::units_to_px_y(std::floor(ux), std::floor(uy));
}

// Ein Zeichenauftrag: Pose (mit Bewegung zur Zeit t, ohne Bewegung einmal die Ruhelage) und Modell an seinem Fuß.
struct Placement {
    ActorModel* am = nullptr;
    std::shared_ptr<const GrnFile> motion;
    std::shared_ptr<const GrnFile> from;  // Überblenden: die vorige Bewegung zur Zeit from_t, Gewicht der neuen
    float from_t = 0, weight = 1;
    bool still = false;  // Objekt ohne Bewegung
    bool lying = false;  // liegender Gegenstand: Ruhelage des Modells, um tilt gedreht
    Vec3 tilt;
    float t = 0;
    double fx = 0, fy = 0, height = 0, a = 1, b = 0;
    int texture = -1;                                       // Items.pak +0x08 als Rückfall
    std::shared_ptr<const std::vector<ScenePiece>> pieces;  // Zubehör (Held)
    std::shared_ptr<const RiderPose> rider;                 // der Reiter, wenn der Körper ein Pferd ist
    double seconds = 0;                                     // Bildzeit der bewegten Zusatzschichten des Zubehörs
    Shadow shadow = Shadow::None;
    float shadow_size = 50;
    float ambient_share = SceneModel::kShareThing;
    bool glow = false;          // art 21: glowing crosses over the body
    std::optional<Mat34> hang;  // art 1010: the neck is fixed here, in the model space of the placement
    bool fades = false;         // Bäume davor werden um die Figur durchsichtig
    int cx = 0, cy = 0;
    ActorHit hit;  // Paket interact: Art und Kennung für den Treffertest
    game::Combat::HealthRing ring;
    float ring_half = 0;
};

// Halbe Ringgröße (fight.md "The health rings"): halbe Größe des Typs (Items.pak, 0 wie 50); bei genau 50 ein
// Drittel der Reichweite gegen sich selbst.
float ring_half_side(int type_size, int reach) {
    const int half = (type_size ? type_size : 50) / 2;
    return float(half == 50 && reach ? reach / 3 : half);
}

// Art 21: FX_CROSS over the body, its grey pulsing.
void apply_glow(SceneModel& m, double seconds, TextureLookup& lookup, TexturePages& pages) {
    constexpr uint32_t kGlowKey = 0x40000015u;  // apart from the keys of the effect layers and the shimmer
    TextureId cross = pages.animated(kGlowKey);
    if (!cross)
        if (const Image* img = lookup.get("FX_CROSS")) cross = pages.animated(kGlowKey, *img);
    const uint32_t g = uint32_t(50.0 * (1.0 + std::sin(seconds * 7.0)));  // 0..100
    m.set_glow(cross, 0xFF000000u | g << 16 | g << 8 | g);
}

// Art 1010: the posed model turned and moved so that its neck is at the given hand, if one holds it.
void hang_by_neck(SceneModel& m, const std::optional<Mat34>& hand) {
    if (!hand) return;
    const int neck = find_bone(m.model().skeleton, "Bip01 Neck");
    if (neck < 0) return;
    const Mat34 move = *hand * inverse(m.world()[size_t(neck)]);
    std::vector<Mat34> world = m.world();
    for (Mat34& w : world) w = move * w;
    m.pose_from_world(world);
}

SceneObject make_object(const Placement& p, const game::View& v, TextureLookup* lookup, TexturePages* pages,
                        const std::shared_ptr<std::vector<ActorHit>>& hits) {
    SceneObject o;
    o.cx = p.cx;
    o.cy = p.cy;
    if (p.fades) {
        o.fades = true;
        o.fade_x = float(v.screen_x(p.fx));
        o.fade_y = float(v.screen_y(p.fy) - (p.height * game::kModelPixels * game::kViewCos + kFadePointUp) * v.zoom);
    }
    o.draw = [p, v, lookup, pages, hits](Renderer& r) {
        SceneModel& m = *p.am->model;
        double height = p.height;
        if (p.lying) {
            const Mat34 turn = rotation_xyz(p.tilt);
            std::vector<Mat34> world = m.bind_world();
            for (Mat34& w : world) w = turn * w;
            m.pose_from_world(world);
            p.am->static_posed = false;
            // Manche Modelle stehen in Tragehöhe (Magierstäbe): schwebend wird ein liegendes Teil auf den Boden gesetzt
            // (vermutet, interact/ground_pose.h).
            height -= (std::max)(0.0f, m.lowest_z());
        } else if (p.still) {
            if (!p.am->static_posed) {
                m.set_motion(nullptr);
                m.pose(0);
                p.am->static_posed = true;
            }
        } else {
            m.set_motion(p.motion);
            m.pose_blend(p.from, p.from_t, p.t, p.weight);
            hang_by_neck(m, p.hang);
            p.am->static_posed = false;
        }
        // Ein liegender Gegenstand zeigt die Textur seines Typs, auch wenn das Modell eine eigene nennt (Tränke
        // gleicher Form in anderer Farbe).
        m.texture_fallback = p.texture;
        m.texture_override = p.lying ? p.texture : -1;
        m.ambient_share = p.ambient_share;
        m.set_glow(0, 0);  // the model is shared
        if (p.glow) apply_glow(m, p.seconds, *lookup, *pages);
        if (p.ring.alpha) draw_health_ring(r, {v, p.fx, p.fy, height, p.ring_half}, p.ring, {*lookup, *pages});
        // Der Schatten kommt unmittelbar vor das Modell, im selben Zug der Liste.
        if (p.shadow == Shadow::Shape) m.draw_shadow(r, v, p.fx, p.fy, height, p.a, p.b);
        if (p.shadow == Shadow::Dots)
            m.draw_shadow_dots(r, v, p.fx, p.fy, height, p.a, p.b, p.shadow_size, *lookup, *pages);
        m.draw(r, v, p.fx, p.fy, height, p.a, p.b, *lookup, *pages);
        float rx0 = m.last_x0, ry0 = m.last_y0, rx1 = m.last_x1, ry1 = m.last_y1;
        if (p.rider) {
            // Der Reiter sitzt auf dem Knochen des Pferdes; die Trefferfläche umfasst beide.
            draw_rider(r, m, *p.rider, v, p.fx, p.fy, height, p.a, p.b, *lookup, *pages, p.seconds);
            const SceneModel& rm = *p.rider->am->model;
            if (rm.last_x1 > rm.last_x0) {
                rx0 = (std::min)(rx0, rm.last_x0);
                ry0 = (std::min)(ry0, rm.last_y0);
                rx1 = (std::max)(rx1, rm.last_x1);
                ry1 = (std::max)(ry1, rm.last_y1);
            }
        }
        if (hits && m.last_x1 > m.last_x0) {
            ActorHit h = p.hit;
            h.x0 = rx0;
            h.y0 = ry0;
            h.x1 = rx1;
            h.y1 = ry1;
            // Ein Reiter trägt den Kopf, über den Zeichen und Namen stehen.
            const SceneModel& head = p.rider ? *p.rider->am->model : m;
            h.head_x = head.last_has_head ? head.last_head_x : (h.x0 + h.x1) * 0.5f;
            h.head_y = head.last_has_head ? head.last_head_y : h.y0;
            h.foot_x = p.fx;
            h.foot_y = p.fy;
            hits->push_back(h);
        }
        // Nach dem Rahmen: die Trefferfläche ist die des Körpers.
        if (p.pieces)
            draw_pieces(r, m, *p.pieces, v, p.fx, p.fy, p.height, p.a, p.b, *lookup, *pages, p.seconds,
                        p.shadow == Shadow::Shape);
        m.set_glow(0, 0);  // the model is shared
    };
    return o;
}

// Dauer des Überblendens nach den Aufrufern des Clip-Spielers (docs/module-model.md "Überblenden").
constexpr double kFadeStand = 0.15;   // Stehen (0x4F717C, 0x5453F6)
constexpr double kFadeMove = 0.125;   // Gehen und Laufen (0x4F552F)
constexpr double kFadeStrike = 0.25;  // Angriff und was auf ihn folgt (OpenSacred fight.md); Tod: angenommen
// Trefferbewegung (0x593770): über der laufenden Bewegung mit dem Gewicht w + (1 - w) * e / 10, e Sekunden seit
// Beginn, bei Tempo 3 (FightPose::time zählt in der Bewegung).
constexpr float kHitWeight = 0.25f, kHitWeightHero = 0.1f;
constexpr float kHitRise = 10.0f, kHitRate = 3.0f;

// Stehen, Gehen oder Laufen stehen schon in p; hier kommt die Kampfbewegung darüber (game/combat.h FightPose,
// docs/module-combat.md) und das Überblenden vom Bild davor. fade nullptr: ohne Überblenden.
void animate(ActorModels& models, ActorModel& am, const game::FightPose& fp, bool hero, bool moving, double move_length,
             MotionFade* fade, double now, Placement& p, bool flying = false) {
    using A = game::FightPose::Action;
    bool loops = true;
    double length = moving ? move_length : kFadeStand;
    if (fade && !moving && fade->playing_once()) length = kFadeStrike;
    if (fp.action != A::None) {
        game::FightMotion kind = game::FightMotion::Stance;
        if (fp.action == A::Attack)
            kind = game::FightMotion::Attack;
        else if (fp.action == A::Hit)
            kind = game::FightMotion::Hit;
        else if (fp.action == A::Dying || fp.action == A::Dead)
            kind = game::FightMotion::Death;
        else if (fp.action == A::Art)
            kind = fp.variant ? game::FightMotion::Slot : game::FightMotion::Attack;
        std::shared_ptr<const GrnFile> m;
        // The Daemon under his form (effect 50) strikes with the slot 147 whatever he holds (0x5469F2 to 0x546A69).
        if (flying && fp.action == A::Attack) m = models.slot_motion(am, 147);
        if (!m) m = models.fight_motion(am, kind, fp.weapon_class, fp.variant);
        // A model without the slot of a spell or art strikes instead.
        if (!m && kind == game::FightMotion::Slot)
            m = models.fight_motion(am, game::FightMotion::Attack, fp.weapon_class, 0);
        if (m) {
            if (fp.action == A::Hit && fade) {
                const MotionFade::Clip under = fade->advance(now);
                if (under.motion) {
                    const float w = hero ? kHitWeightHero : kHitWeight;
                    p.from = under.motion;
                    p.from_t = under.t;
                    p.motion = m;
                    p.t = float(fp.time);
                    p.weight = (std::min)(1.0f, w + (1.0f - w) * float(fp.time) / kHitRate / kHitRise);
                    return;
                }
            }
            p.motion = m;
            p.t = float(fp.time);
            loops = fp.action == A::Stance;
            if (!loops) length = kFadeStrike;
        }
    }
    if (!fade || !p.motion) return;
    const MotionFade::Mix mix = fade->play({p.motion, p.t, loops}, now, length);
    if (!mix.from.motion) return;
    p.from = mix.from.motion;
    p.from_t = mix.from.t;
    p.weight = mix.weight;
}

// Zeit in der Bewegung: eine einmalige bleibt am Ende stehen.
float clip_time_at(const MotionFade::Clip& c, double t) {
    if (c.loops || !c.motion) return float(t);
    return float((std::max)(0.0, (std::min)(t, double(c.motion->animation.duration) - 0.005)));
}

}  // namespace

MotionFade::Mix MotionFade::play(const Clip& c, double now, double length) {
    if (cur_.motion && (now < seen_ || now - seen_ > 0.5)) *this = MotionFade();
    if (cur_.motion && (c.motion != cur_.motion || (!c.loops && c.t < cur_.t - 0.05f))) {
        old_ = cur_;
        old_.t = clip_time_at(cur_, cur_.t + (now - seen_) * rate_);
        old_rate_ = rate_;
        rate_ = 1;
        start_ = now;
        length_ = length;
    } else if (cur_.motion && now > seen_) {
        const float rate = float((c.t - cur_.t) / (now - seen_));
        if (rate > 0 && rate < 8) rate_ = rate;
    }
    cur_ = c;
    seen_ = now;
    Mix m;
    if (!old_.motion) return m;
    const double e = now - start_;
    if (e >= length_) {
        old_ = Clip();
        return m;
    }
    m.from = old_;
    m.from.t = clip_time_at(old_, old_.t + e * old_rate_);
    m.weight = float(e / length_);
    return m;
}

MotionFade::Clip MotionFade::advance(double now) {
    if (cur_.motion && now > seen_) {
        cur_.t = clip_time_at(cur_, cur_.t + (now - seen_) * rate_);
        seen_ = now;
    }
    return cur_;
}

ActorScene::ActorScene(game::GameSession& session, ActorModels& models, TextureLookup& lookup, TexturePages& pages)
    : s_(session), models_(models), lookup_(lookup), pages_(pages) {}

std::shared_ptr<const RiderPose> ActorScene::build_rider(double now) {
    auto rp = std::make_shared<RiderPose>();
    rp->am = hero_model(now);
    if (!rp->am || !rp->am->model) return nullptr;
    const game::FightPose pose = s_.has_combat() ? s_.combat().hero_pose() : game::FightPose();
    const int slot = rider_slot(models_, *rp->am, pose);
    rp->motion = slot ? models_.slot_motion(*rp->am, slot) : nullptr;
    using A = game::FightPose::Action;
    rp->t = pose.action == A::Attack || pose.action == A::Art ? float(pose.time) : float(s_.time());
    const game::ActorType& ht = s_.types().get(hero_type());
    rp->texture = ht.texture ? int(ht.texture) : -1;
    rp->pieces = load_pieces(models_, hero_pieces_, now);
    return rp;
}

int32_t ActorScene::hero_type() const {
    return s_.has_combat() ? s_.combat().hero_type() : int32_t(s_.hero_setup().hero_class);
}

ActorModel* ActorScene::hero_model(double now) {
    const int32_t type = hero_type();
    if (type == int32_t(s_.hero_setup().hero_class)) return models_.get(s_.hero_setup().model, now);
    const std::string& model = s_.types().get(type).model;
    models_.preload(model, now);  // at once: she must not be missing in the picture of the change
    return models_.get(model, now);
}

void ActorScene::update_hero_outfit() {
    if (!s_.has_character()) return;
    OutfitSlots slots = worn_slots(s_.character().inventory());
    // Art 1010 holds its target in the right hand in place of the weapon (0x50308D).
    const bool holds = s_.has_combat() && s_.combat().arts().holds_up();
    if (holds) slots[rules::kRightHand] = 0;
    const int32_t type = hero_type();
    if (hero_dressed_ == type && slots == hero_slots_) return;
    hero_slots_ = slots;
    hero_dressed_ = type;
    hero_pieces_ = hero_outfit(s_.data().items, uint32_t(type), slots);
    if (holds)  // the default item of the class would fill the empty hand again
        hero_pieces_.erase(std::remove_if(hero_pieces_.begin(), hero_pieces_.end(),
                                          [](const OutfitPiece& p) { return p.slot == rules::kRightHand; }),
                           hero_pieces_.end());
}

std::vector<OutfitPiece> ActorScene::pieces_of(const game::Creature& c) const {
    // Klasse 0: ohne die Standardteile der Helden.
    return hero_outfit(s_.data().items, 0, creature_slots(s_.data().items, s_.data().weapons, c.equipment));
}

int ActorScene::preload_around(int cx, int cy, int radius, double now) {
    std::set<std::string> names;
    names.insert(s_.hero_setup().model);
    if (s_.hero_setup().hero_class == rules::kVampiressDay) names.insert(s_.types().get(rules::kVampiressNight).model);
    update_hero_outfit();
    for (const OutfitPiece& p : hero_pieces_) names.insert(p.model);
    for (const game::Creature& c : s_.population().creatures())
        if (!c.gone && std::abs(c.cell_x() - cx) <= radius && std::abs(c.cell_y() - cy) <= radius) {
            names.insert(s_.types().get(c.type).model);
            for (const OutfitPiece& p : pieces_of(c)) names.insert(p.model);
        }
    for (const game::WorldObject& o : s_.population().objects())
        if (!o.gone && std::abs(o.cx - cx) <= radius && std::abs(o.cy - cy) <= radius &&
            s_.types().get(o.type).category != 12)
            names.insert(s_.types().get(o.type).model);
    int n = 0;
    for (const std::string& name : names) n += models_.preload(name, now) ? 1 : 0;
    return n;
}

void ActorScene::collect(const game::View& v, double now, std::vector<SceneObject>& out) {
    stats_ = ActorSceneStats();
    hits_->clear();
    game::SectorStore& store = s_.store();
    game::Terrain& terrain = s_.terrain();
    const double margin = 400.0 * v.zoom;
    TextureLookup* lookup = &lookup_;
    TexturePages* pages = &pages_;
    auto tex_of = [](const game::ActorType& t) { return t.texture ? int(t.texture) : -1; };

    // Held: Modell der Klasse, Stehen und Laufen (erste belegte Plätze der Reihen, wie -preview game 1 und 40).
    {
        const game::Hero& h = s_.game().hero();
        // Im Sattel ist der Körper das Pferd, der Held sitzt als Reiter darauf (scene/riding.h).
        const game::Creature* mount = s_.has_horses() ? s_.horses().mounted() : nullptr;
        Placement p;
        p.am = mount ? models_.get(s_.types().get(mount->type).model, now) : hero_model(now);
        if (p.am && p.am->model) {
            foot_point(h.x, h.y, p.fx, p.fy);
            p.height = s_.game().hero_height() + float(h.lift);
            game::grid_dir_to_model(h.dir_x, h.dir_y, p.a, p.b);
            const int wc = s_.has_combat() && !mount ? s_.combat().hero_pose().weapon_class : 0;
            p.motion = s_.game().flying() && !mount ? models_.flight_motion(*p.am, h.anim, wc)
                                                    : models_.gait_motion(*p.am, h.anim, wc);
            p.t = float(h.clip_time);
            const game::FightPose pose =
                s_.has_combat() && !mount ? s_.combat().hero_pose() : game::FightPose();  // das Pferd kämpft nie
            // Die Dauer beim Loslaufen hängt am Tempo des Helden (game::Hero::fade_len).
            animate(models_, *p.am, pose, true, h.anim != game::Gait::Stand, h.fade_left > 0 ? h.fade_len : kFadeMove,
                    blend_motions ? &hero_fade_ : nullptr, s_.time(), p, s_.game().flying() && !mount);
            const game::ActorType& ht = s_.types().get(mount ? mount->type : hero_type());
            p.texture = tex_of(ht);
            p.shadow = creature_shadow(ht, h.floor);
            p.shadow_size = float(ht.hit_size);
            p.ambient_share = light_share(ht);
            p.glow = s_.has_combat() && s_.combat().arts().effect_left(21) > 0;
            p.cx = h.cell_x();
            p.cy = h.cell_y();
            p.hit.kind = ActorHit::Hero;
            p.fades = true;
            if (s_.has_combat()) p.ring = s_.combat().health_ring(0);
            // Der Held: anderthalbfach (zu Pferd am Ort des Pferds).
            p.ring_half = float(int(ring_half_side(s_.types().get(hero_type()).hit_size, 0) * 1.5f));
            update_hero_outfit();
            if (mount)
                p.rider = build_rider(now);
            else
                p.pieces = std::make_shared<const std::vector<ScenePiece>>(load_pieces(models_, hero_pieces_, now));
            // Mit Absicht die über Sitzungen laufende Zeit statt der Bildzeit: auch der Zähler des Originals beginnt
            // beim Laden nicht neu (0x406592).
            p.seconds = now;
            out.push_back(make_object(p, v, lookup, pages, hits_));
        }
    }

    if (draw_creatures) {
        const uint32_t ridden = s_.has_horses() ? s_.horses().mount() : 0;
        for (const game::Creature& c : s_.population().creatures()) {
            if (c.gone || c.id == ridden) continue;  // das Pferd unter dem Reiter zeichnet der Held-Block
            Placement p;
            foot_point(c.x, c.y, p.fx, p.fy);
            if (!on_screen(v, p.fx, p.fy, margin) || !store.loaded(c.sector_x(), c.sector_y()) ||
                !layer_shown(s_, c.cell_x(), c.cell_y(), c.floor)) {
                ++stats_.culled;
                continue;
            }
            const game::ActorType& t = s_.types().get(c.type);
            p.am = models_.get(t.model, now);
            if (!p.am || !p.am->model) {
                ++stats_.missing_models;
                continue;
            }
            ActorModel& am = *p.am;
            p.motion = c.stride == game::Stride::Run    ? (am.run ? am.run : am.walk)
                       : c.stride == game::Stride::Walk ? (am.walk ? am.walk : am.run)
                                                        : am.stand;
            if (!p.motion) p.motion = am.stand;
            p.height = terrain.stand_height(c.x, c.y, c.floor);
            game::grid_dir_to_model(c.dir_x, c.dir_y, p.a, p.b);
            p.t = float(c.clip_time + (c.stride == game::Stride::Stand ? c.clip_phase : 0.0));
            const game::FightPose pose = s_.has_combat() ? s_.combat().pose(c.id) : game::FightPose();
            animate(models_, am, pose, false, c.stride != game::Stride::Stand, kFadeMove,
                    blend_motions ? &fades_[c.id] : nullptr, s_.time(), p);
            // PlayAnim der Skripte geht vor, auch vor dem Liegen eines Toten.
            if (c.scripted_clip)
                if (const std::shared_ptr<const GrnFile> m = models_.slot_motion(am, c.scripted_clip)) {
                    p.motion = m;
                    p.t = float(c.scripted_clip_time);
                    p.from.reset();
                }
            if (c.pose_slot)
                if (const std::shared_ptr<const GrnFile> m = models_.slot_motion(am, c.pose_slot)) {
                    p.motion = m;
                    p.t = (std::min)(float(c.pose_time), m->animation.duration - 0.001f);
                    p.from.reset();
                }
            p.height += c.lift;
            // Art 1010 (0x44C670): the target's neck hangs at the Gladiator's right hand and turns with it, so it is
            // placed where he is.
            const game::FightPose his = s_.has_combat() ? s_.combat().hero_pose() : game::FightPose();
            if (c.pose_slot == 175 && his.action == game::FightPose::Action::Art && his.variant == 202)
                if (const std::optional<Mat34> hand =
                        models_.bone_matrix(s_.types().get(hero_type()).model, his.variant, "Bip01 R Hand", his.time)) {
                    const game::Hero& h = s_.game().hero();
                    p.hang = hand;
                    foot_point(h.x, h.y, p.fx, p.fy);
                    p.height = s_.game().hero_height();
                    game::grid_dir_to_model(h.dir_x, h.dir_y, p.a, p.b);
                }
            // Außer dem Helden: seine Begleiter und wer kämpft (0x631485 bis 0x6315EA). Der Fall "feindlich mit
            // Fernwaffe, ohne schon zu kämpfen" fehlt.
            using A = game::FightPose::Action;
            p.fades = c.follows() || pose.action == A::Stance || pose.action == A::Attack || pose.action == A::Hit;
            if (!c.equipment.empty()) {
                const std::vector<OutfitPiece> held = pieces_of(c);
                if (!held.empty())
                    p.pieces = std::make_shared<const std::vector<ScenePiece>>(load_pieces(models_, held, now));
                p.seconds = now;
            }
            p.texture = tex_of(t);
            p.shadow = creature_shadow(t, c.floor);
            p.shadow_size = float(t.hit_size);
            p.ambient_share = light_share(t);
            p.cx = p.hang ? s_.game().hero().cell_x() : c.cell_x();
            p.cy = p.hang ? s_.game().hero().cell_y() : c.cell_y();
            p.hit.kind = ActorHit::Creature;
            p.hit.id = c.id;
            if (s_.has_combat() && !p.hang) p.ring = s_.combat().health_ring(c.id);
            p.ring_half = ring_half_side(t.hit_size, p.ring.reach);
            out.push_back(make_object(p, v, lookup, pages, hits_));
            ++stats_.creatures;
        }
    }

    // Stände längst nicht mehr gezeichneter Kreaturen vergessen.
    for (auto it = fades_.begin(); it != fades_.end();)
        it = s_.time() - it->second.seen() > 2.0 ? fades_.erase(it) : std::next(it);

    if (draw_objects) {
        for (const game::WorldObject& ob : s_.population().objects()) {
            if (ob.gone) continue;
            Placement p;
            const double ux = ob.has_point ? ob.px : ob.x, uy = ob.has_point ? ob.py : ob.y;
            p.fx = game::units_to_px_x(ux, uy);
            p.fy = game::units_to_px_y(ux, uy);
            if (!on_screen(v, p.fx, p.fy, margin) || !store.loaded(ob.sector_x(), ob.sector_y()) ||
                !layer_shown(s_, ob.cx, ob.cy, ob.floor)) {
                ++stats_.culled;
                continue;
            }
            const game::ActorType& t = s_.types().get(ob.type);
            if (t.category == 12) continue;  // Effekte: Partikel, kein Modell
            p.am = models_.get(t.model, now);
            if (!p.am || !p.am->model) {
                ++stats_.missing_models;
                continue;
            }
            // Standhöhe der Zelle auf ihrer Ebene (docs/02 §7.3: "at the object's height on its level"); ein liegender
            // Gegenstand auf dem Boden an seinem Punkt.
            p.height = terrain.stand_height(ob.lying ? ux : ob.x, ob.lying ? uy : ob.y, ob.floor) + float(ob.lift);
            double gx = 1, gy = 1;
            game::heading_to_grid(ob.heading, gx, gy);
            game::grid_dir_to_model(gx, gy, p.a, p.b);
            p.still = true;
            p.lying = ob.lying;
            p.tilt = ob.tilt;
            // Paket interact: Öffnen und Schließen (Plätze 170, 171) ab pose_time auf der Uhr der Sitzung, am Ende
            // gehalten; ohne die Bewegung im Modell bleibt die Ruhelage.
            if (ob.pose == 170 || ob.pose == 171) {
                const std::shared_ptr<const GrnFile>& m = ob.pose == 170 ? p.am->activate : p.am->deactivate;
                if (m) {
                    const double dur = double(m->animation.duration);
                    double tp = s_.time() - ob.pose_time;
                    if (tp < 0) tp = 0;
                    if (dur > 0 && tp > dur * 0.999) tp = dur * 0.999;
                    p.still = false;
                    p.motion = m;
                    p.t = float(tp);
                }
            }
            p.texture = tex_of(t);
            if (t.category == 4 && !ob.lying) p.shadow = Shadow::Shape;
            p.ambient_share = light_share(t);
            p.cx = ob.cx;
            p.cy = ob.cy;
            p.hit.kind = ActorHit::Object;
            p.hit.id = ob.id;
            out.push_back(make_object(p, v, lookup, pages, hits_));
            ++stats_.objects;
        }
    }
}

}  // namespace sacred::scene
