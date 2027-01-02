#include "combat_view.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "flow/soundtrack.h"
#include "game/arts.h"
#include "game/coords.h"
#include "game/session.h"
#include "gamedata/sound_bank.h"
#include "gamedata/sound_profile_pick.h"
#include "hud/hud_images.h"
#include "scene/art_fx.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

// Hörweite der Kampftöne in Welteinheiten (eigene Festlegung; die Lautstärkekurve des Originals ist nicht gelesen).
constexpr double kHearing = 1500.0;
// Kopfhöhe über der Standhöhe in Modelleinheiten für die Schadenszahl (eigene Festlegung, etwa Kopf eines Menschen).
constexpr double kHead = 110.0;

}  // namespace

int CombatView::rand() {
    rand_state_ = rand_state_ * 214013u + 2531011u;  // wie rand() der C-Bibliothek
    return int((rand_state_ >> 16) & 0x7FFF);
}

uint32_t CombatView::pick(game::GameSession& s, const std::vector<scene::ActorHit>& hits, const game::View& v, float mx,
                          float my) const {
    if (!s.has_combat()) return 0;
    const uint32_t seen = pick_drawn(s, hits, mx, my);
    return seen ? seen : s.combat().enemy_at(v, mx, my);
}

uint32_t CombatView::pick_drawn(game::GameSession& s, const std::vector<scene::ActorHit>& hits, float mx,
                                float my) const {
    if (!s.has_combat()) return 0;
    game::Combat& cb = s.combat();
    uint32_t best = 0;
    double best_foot = -1e18;
    for (const scene::ActorHit& h : hits) {
        if (h.kind != scene::ActorHit::Creature) continue;
        if (mx < h.x0 || mx > h.x1 || my < h.y0 || my > h.y1) continue;
        if (!cb.attackable(h.id)) continue;
        if (h.foot_y > best_foot) {  // die vorderste Figur (größtes Y des Fußpunkts) gewinnt
            best_foot = h.foot_y;
            best = h.id;
        }
    }
    return best;
}

void CombatView::play(game::GameSession& s, const std::vector<game::CombatEvent>& events, const game::View& v,
                      flow::Soundtrack& out, const SoundBank* bank) {
    if (!bank) return;  // ohne Ton (-mute); im Hintergrundmodus ist das Gerät stumm (core/background.h)
    const game::Hero& h = s.game().hero();
    for (const game::CombatEvent& e : events) {
        if (!e.sound && (!e.profile || e.group < 0)) continue;
        const uint16_t id = e.sound ? e.sound : bank->pick(e.profile, e.group, uint32_t(rand()));
        if (!id) continue;
        if (e.kind == game::CombatEvent::Kind::Cry) {
            if (!out.playing(cry_)) cry_ = out.voice(id, 0.8f);
            continue;
        }
        const double d = std::hypot(e.x - h.x, e.y - h.y);
        if (d > kHearing) continue;
        const float volume = float(0.8 * (1.0 - d / kHearing));
        const double sx = v.screen_x(game::units_to_px_x(e.x, e.y));
        const float pan = float(std::clamp((sx - v.width * 0.5) / (v.width * 0.5), -1.0, 1.0));
        if (!e.sound && profile_kind(e.profile) == ProfileKind::Creature)
            out.voice(id, volume, pan);
        else
            out.sound(id, volume, pan);
    }
}

void CombatView::loops(game::GameSession& s, flow::Soundtrack& out, const SoundBank* bank) {
    if (!bank) return;
    const game::Hero& h = s.game().hero();
    std::map<uint16_t, float> volumes;
    for (const game::ArtLoop& l : s.combat().arts().loops()) {
        const float volume = float(0.8 * (1.0 - std::hypot(l.x - h.x, l.y - h.y) / kHearing));
        volumes[l.sound] = (std::max)(volumes[l.sound], volume);  // the nearest of the same kind
    }
    for (const auto& [id, voice] : loops_)
        if (!volumes.count(id)) volumes[id] = 0.0f;  // over: stop it
    for (const auto& [id, volume] : volumes) loops_[id] = out.loop_sound(loops_[id], id, volume);
}

void CombatView::draw(Ui& ui, const game::GameSession& s, const game::View& v) const {
    if (!s.has_combat()) return;
    const int floor = s.game().hero().floor;
    // Effekte der Kampfkünste, einfach gehalten: Ringe aus Punkten, Geschosse und kurze Funken.
    for (const game::ArtVisual& a : s.combat().arts().visuals()) {
        if (a.floor != floor || scene::art_draws_fx(a.art, a.kind)) continue;  // Teilchen zeichnen sie schon
        const double z = a.height * game::kModelPixels * game::kViewCos;
        auto dot = [&](double ux, double uy, double up, float size, uint32_t color) {
            const double sx = v.screen_x(game::units_to_px_x(ux, uy));
            const double sy = v.screen_y(game::units_to_px_y(ux, uy) - z - up);
            float vx = 0, vy = 0;
            ui.scale().to_virtual(float(sx), float(sy), vx, vy);
            hud::fill_rect(ui, RectF{vx - size * 0.5f, vy - size * 0.5f, size, size}, Anchor::TopLeft, color);
        };
        const uint32_t rgb = a.color & 0x00ffffffu;
        if (a.kind == game::ArtVisual::Kind::Bolt) {
            dot(a.x, a.y, 80, 14, 0x60000000u | rgb);
            dot(a.x, a.y, 80, 6, 0xff000000u | rgb);
            continue;
        }
        const bool ring = a.kind == game::ArtVisual::Kind::Ring;
        const double t = ring ? 1.0 : std::clamp(a.age / a.life, 0.0, 1.0);
        const double radius = ring ? a.radius : a.radius * (0.3 + 0.7 * t);
        const uint32_t alpha = ring ? 0xa0u : uint32_t(230.0 * (1.0 - t));
        const int n = 20;
        for (int i = 0; i < n; ++i) {
            const double w = 6.283185307 * i / n + (ring ? a.age : 0.0);
            dot(a.x + std::cos(w) * radius, a.y + std::sin(w) * radius, ring ? 4 : 30 + 80 * t, 5, alpha << 24 | rgb);
        }
    }

    TextStyle st = style_font3();
    st.outline = 0xff000000u;
    for (const game::DamageNumber& n : s.combat().numbers()) {
        if (n.floor != floor) continue;
        const double sx = v.screen_x(game::units_to_px_x(n.x, n.y)) + 18.0 * v.zoom;
        const double sy = v.screen_y(game::units_to_px_y(n.x, n.y)) -
                          (n.height + kHead) * game::kModelPixels * game::kViewCos * v.zoom -
                          n.age * game::DamageNumber::kRise * v.zoom;
        float vx = 0, vy = 0;
        ui.scale().to_virtual(float(sx), float(sy), vx, vy);
        double a = 1.0;
        if (n.age > game::DamageNumber::kFull)
            a = 1.0 - (n.age - game::DamageNumber::kFull) / (game::DamageNumber::kLife - game::DamageNumber::kFull);
        st.color = n.color ? n.color : n.by_hero ? 0xffffff00u : 0xffff0000u;
        ui.text(std::to_string(n.value), st, vx, vy, TextAlign::Left, float(std::clamp(a, 0.0, 1.0)));
    }
}

}  // namespace sacred
