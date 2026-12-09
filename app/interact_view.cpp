#include "interact_view.h"

#include <algorithm>
#include <cmath>

#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "rules/balance.h"
#include "rules/item_rules.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

const float kWindowW = 640.0f;  // OpenSacred "The window's layout"
const float kLine = 25.0f;
const uint32_t kNameColor = 0xFFFFFFFFu;
const uint32_t kBodyColor = 0xFFFFFFFFu;  // Vorgabe weiß, Gelb kommt aus "<color=...>" im Text
const uint32_t kButtonColor = 0xFF00FF00u;
const uint32_t kButtonHover = 0xFFFFFF00u;

TextStyle window_style() {
    // Schrift 3 (AntiquaSSK 16, 21 Pixel): das Dialogfenster nimmt Schrift 3 und Breite 624 (interface.md, gesehen
    // am Dialog von Leandra), Text 0xFFFFFF80 wie im Orakel (slice1a p06), der Name weiß.
    return style_font3();
}

// Bildschirmrechteck in virtuelle Koordinaten des mittigen Rechtecks (für Ui::fill).
RectF to_virtual(const Ui& ui, float x0, float y0, float x1, float y1) {
    const UiScale& s = ui.scale();
    return RectF{(x0 - s.off_x) / s.scale, (y0 - s.off_y) / s.scale, (x1 - x0) / s.scale, (y1 - y0) / s.scale};
}

// Deckkraft eines abgedunkelten Schilds (Karte 3348, 40 Prozent) und der Farbwert mit diesem Anteil seines Alphas.
constexpr float kDimAlpha = 0.4f;
uint32_t faded(uint32_t color, float k) {
    const uint32_t a = uint32_t(std::lround(double(color >> 24) * double(k)));
    return (a << 24) | (color & 0x00FFFFFFu);
}

}  // namespace

InteractHover InteractView::pick(const interact::Interaction& in, game::GameSession& s,
                                 const std::vector<scene::ActorHit>& hits, float mx, float my,
                                 const game::CellPos* cell, uint32_t foe, bool items_first) const {
    InteractHover best;
    if (foe && !items_first) return best;
    auto wanted = [&](const scene::ActorHit& h) {
        if (h.kind == scene::ActorHit::Creature) {
            for (const game::Creature& c : s.population().creatures())
                if (c.id == h.id)
                    return !c.gone && (!in.talk_of(c).empty() || in.is_trader(c) || in.is_horse_target(c));
            return false;
        }
        if (h.kind == scene::ActorHit::Object) {
            for (const game::WorldObject& o : s.population().objects())
                if (o.id == h.id) return in.usable_object(o);
        }
        return false;
    };
    for (const ItemLabel& l : labels_)
        if (mx >= l.x0 && mx <= l.x1 && my >= l.y0 && my <= l.y1 && in.ground_item(l.id)) {
            best.kind = scene::ActorHit::Object;
            best.id = l.id;
            best.x0 = l.x0;
            best.y0 = l.y0 + 20.0f;
            best.x1 = l.x1;
            best.y1 = l.y1;
            return best;
        }
    // Später gezeichnete Modelle liegen vorn.
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        const scene::ActorHit& h = *it;
        if (mx < h.x0 || mx > h.x1 || my < h.y0 || my > h.y1 || !wanted(h)) continue;
        if (foe && !(h.kind == scene::ActorHit::Object && in.ground_item(h.id))) continue;
        best.kind = h.kind;
        best.id = h.id;
        best.x0 = h.x0;
        best.y0 = h.y0;
        best.x1 = h.x1;
        best.y1 = h.y1;
        return best;
    }
    if (foe || !cell) return best;
    for (const scene::ActorHit& h : hits) {
        if (!wanted(h)) continue;
        bool same = false;
        if (h.kind == scene::ActorHit::Creature) {
            for (const game::Creature& c : s.population().creatures())
                if (c.id == h.id) same = c.cell_x() == cell->x && c.cell_y() == cell->y;
        } else {
            for (const game::WorldObject& o : s.population().objects())
                if (o.id == h.id) {
                    const int ox = o.has_point ? game::unit_to_cell(o.px) : o.cx;
                    const int oy = o.has_point ? game::unit_to_cell(o.py) : o.cy;
                    same = std::abs(ox - cell->x) <= 0 && std::abs(oy - cell->y) <= 0;
                }
        }
        if (same) {
            best.kind = h.kind;
            best.id = h.id;
            best.x0 = h.x0;
            best.y0 = h.y0;
            best.x1 = h.x1;
            best.y1 = h.y1;
        }
    }
    return best;
}

bool InteractView::dialog_point(int button, float& x, float& y) const {
    if (window_box_.w <= 0) return false;
    RectF r = window_box_;
    if (!buttons_.empty()) {
        if (button < 0 || size_t(button) >= buttons_.size()) return false;
        r = buttons_[size_t(button)];
    }
    x = r.x + r.w * 0.5f;
    y = r.y + r.h * 0.5f;
    return true;
}

bool InteractView::label_point(uint32_t object, float& x, float& y) const {
    for (const ItemLabel& l : labels_)
        if (l.id == object) {
            x = (l.x0 + l.x1) * 0.5f;
            y = (l.y0 + l.y1) * 0.5f;
            return true;
        }
    return false;
}

bool InteractView::click(interact::Interaction& in, const InteractHover& h) const {
    if (h.kind == scene::ActorHit::Creature) return in.click_creature(h.id);
    if (h.kind == scene::ActorHit::Object) return in.click_object(h.id);
    return false;
}

void InteractView::draw_label(Ui& ui, const std::string& s, float sx, float sy, uint32_t color, float size) {
    if (s.empty() || !ui.renderer()) return;
    TextStyle st = style_font1();
    st.size = size;
    st.color = color;
    st.outline = 0xFF000000u;
    st.outline_width = 1.2f;
    ui.painter().draw(ui.renderer(), s, st, ui.scale().scale, sx, sy, TextAlign::Center);
}

void InteractView::draw_window(Ui& ui, interact::Interaction& in, game::GameSession& s, const UiInput& input,
                               bool* used) {
    const interact::DialogWindow& w = in.window();
    const float sc = ui.scale().scale;
    const TextStyle st = window_style();
    const float text_w = kWindowW - 16.0f;
    // Text: Name (ohne Popup), zwei Zeilenumbrüche, die Texte in Reihenfolge (0x6E70D0).
    std::vector<interact::Interaction::TextRun> body;
    uint32_t color = 0;
    for (size_t i = 0; i < w.text_keys.size(); ++i) {
        if (i) body.push_back({"\n", color});
        for (interact::Interaction::TextRun r : in.display_runs(w.text_keys[i])) {
            if (r.color) color = r.color;
            r.color = color;
            body.push_back(std::move(r));
        }
    }
    while (!body.empty() && (body.front().text.empty() || body.front().text.front() == '\n')) {
        if (body.front().text.empty())
            body.erase(body.begin());
        else
            body.front().text.erase(0, 1);
    }
    std::string name;
    if (w.speaker) {
        for (const game::Creature& c : s.population().creatures())
            if (c.id == w.speaker) name = in.creature_name(c);
    }
    // Je Farbabschnitt umbrochen; ein Umbruch am Anfang eines Abschnitts beendet nur die laufende Zeile.
    std::vector<std::pair<std::vector<TextLine>, uint32_t>> groups;
    size_t line_count = 0;
    bool open_line = false;
    for (size_t i = 0; i < body.size(); ++i) {
        std::string t = body[i].text;
        if (open_line && !t.empty() && t.front() == '\n') t.erase(0, 1);
        if (t.empty()) {
            if (!body[i].text.empty()) open_line = false;
            continue;
        }
        open_line = t.back() != '\n';
        // Nur wenn noch ein Abschnitt folgt: sein erster Umbruch zählt schon als Zeile dieses Abschnitts.
        if (!open_line && i + 1 < body.size()) t.pop_back();
        groups.push_back({ui.painter().wrap(t, st, sc, text_w * sc), body[i].color});
        line_count += groups.back().first.size();
    }
    const float name_h = name.empty() ? 0.0f : 2.0f * kLine;
    // Knöpfe: die ersten vier, je Beschriftungsbreite; Zeilen nach Summe (32 + w) / W + 1.
    std::vector<std::string> labels;
    std::vector<float> widths;
    for (size_t i = 0; i < w.buttons.size() && i < 4; ++i) {
        labels.push_back(in.display_text(w.buttons[i].label_key));
        widths.push_back(ui.text_width(labels.back(), st));
    }
    float sum = 0;
    for (float x : widths) sum += 32.0f + x;
    const int rows = labels.empty() ? 0 : int(sum / kWindowW) + 1;
    // Abstände am Orakel (slice1a p06) gemessen: erste Zeile 17 Pixel tiefer, Knopfzeile 16 tiefer, Unterkante 13
    // näher.
    const float text_h = float(line_count) * kLine + 28.0f;
    const float h = 25.0f + name_h + text_h + float(rows) * (kLine + 4.0f) + 5.0f;
    const RectF box{512.0f - kWindowW * 0.5f, 384.0f - h * 0.5f + 2.0f, kWindowW, h};  // Oberkante gemessen: 2 tiefer
    window_box_ = ui.screen(box);
    ui.fill(box, 0x9F000000u);  // schwarz, Deckung 0x9F (am Orakel gemessen: 0,376 der Helligkeit darunter)
    // Rahmen wie cUI_Tooltip (0x727B30): Stück 21 oben ab (4, -4) und unten ab (4, H - 3), 34 links bei -4 und rechts
    // bei W, 55 an den Ecken.
    ui.piece(21, box.x + 4, box.y - 4, box.w - 4, 6);
    ui.piece(21, box.x + 4, box.y + box.h - 3, box.w - 4, 6);
    ui.piece(34, box.x - 4, box.y, 6, box.h);
    ui.piece(34, box.x + box.w, box.y, 6, box.h);
    ui.piece(1055, box.x - 13, box.y - 11);
    ui.piece(55, box.x + box.w - 24, box.y - 11);
    ui.piece(3055, box.x - 13, box.y + box.h - 8);
    ui.piece(2055, box.x + box.w - 24, box.y + box.h - 8);
    float y = box.y + 25.0f + st.size;
    if (!name.empty()) {
        TextStyle ns = st;
        ns.color = kNameColor;
        ui.text(name, ns, box.x + 5.0f, y);
        y += name_h;
    }
    const RectF tl = ui.screen(RectF{box.x + 5.0f, y, text_w, 1});
    TextStyle bodyst = st;
    float line_y = tl.y;
    for (const auto& g : groups) {
        bodyst.color = g.second ? g.second : kBodyColor;
        ui.painter().draw_lines(ui.renderer(), g.first, bodyst, sc, tl.x, line_y, kLine * sc, text_w * sc, true);
        line_y += float(g.first.size()) * kLine * sc;
    }
    y += text_h;
    // Knopfzeile: freie Breite gleichmäßig vor, zwischen und hinter den Beschriftungen (W - Summe w) / (n + 1).
    if (!labels.empty()) {
        float wsum = 0;
        for (float x : widths) wsum += x;
        const float gap = (kWindowW - wsum) / float(labels.size() + 1);
        float x = box.x + gap;
        for (size_t i = 0; i < labels.size(); ++i) {
            buttons_.push_back(ui.screen(RectF{x, y - st.size, widths[i], st.size + 8.0f}));
            x += widths[i] + gap;
        }
        x = box.x + gap;
        for (size_t i = 0; i < labels.size(); ++i) {
            const RectF hit{x - 6.0f, y - st.size, widths[i] + 12.0f, st.size + 8.0f};
            const bool hover = ui.hover(hit);
            TextStyle bs = st;
            bs.color = hover ? kButtonHover : kButtonColor;
            ui.text(labels[i], bs, x, y);
            if (hover && input.mouse_pressed) {
                *used = true;
                in.choose(int(i));
                return;
            }
            x += widths[i] + gap;
        }
    } else if (input.mouse_pressed) {
        *used = true;
        in.dismiss();
    }
    if (input.mouse_pressed && ui.hover(box)) *used = true;
}

rules::LootShow InteractView::loot_show(const interact::GroundItem& g, game::GameSession& s) {
    if (!loot_.active() || !s.loaded()) return rules::LootShow::Normal;
    const GameData& gd = s.data();
    if (sets_data_ != &gd) {
        sets_ = rules::SetIndex(gd.sets);
        sets_data_ = &gd;
    }
    rules::LootItemInfo info;
    info.gold = g.item.gold > 0;
    info.quest = g.quest || g.scripted;
    info.cls = rules::loot_class_of(g.item.category);
    info.tier = rules::loot_tier_of(g.item.values, sets_.set_of(g.item.type) != 0);
    if (loot_.needs_worth()) info.worth = rules::item_worth(rules::Balance(gd.balance), g.item.values, g.item.category);
    return loot_.decide(info);
}

void InteractView::world(Ui& ui, interact::Interaction& in, game::GameSession& s, const game::View& view,
                         const std::vector<scene::ActorHit>& hits, const InteractHover& hover, const UiInput& input) {
    const float sc = ui.scale().scale;
    // Schilder der liegenden Gegenstände.
    labels_.clear();
    for (const scene::ActorHit& h : hits) {
        if (h.kind != scene::ActorHit::Object) continue;
        const interact::GroundItem* g = in.ground_item(h.id);
        if (!g) continue;
        const std::string name = in.item_name(g->item);
        TextStyle st = style_font7();
        st.size = 14;
        st.color = g->item.gold > 0 ? 0xFFFFD040u : 0xFFFFFFFFu;
        // Über dem gezeichneten Modell, damit das Schild den Gegenstand nicht verdeckt.
        const float sx = float(view.screen_x(h.foot_x));
        const float wv = ui.text_width(name, st) + 10.0f;
        const RectF v = to_virtual(ui, sx, h.y0, sx, h.y0);
        const RectF box{v.x - wv * 0.5f, v.y - 20.0f, wv, 18.0f};
        const bool lit = hover.kind == scene::ActorHit::Object && hover.id == h.id;
        // Lootfilter (Karte 3348): nur die Anzeige. Die Fläche bleibt Trefferfläche (Aufheben, Autopilot), auch
        // verdeckt; unter dem Zeiger erscheint der Name in voller Stärke.
        const rules::LootShow show = lit ? rules::LootShow::Normal : loot_show(*g, s);
        if (show != rules::LootShow::Hidden) {
            const float k = show == rules::LootShow::Dim ? kDimAlpha : 1.0f;
            st.color = faded(st.color, k);
            ui.fill(box, faded(lit ? 0xD0303030u : 0xA0000000u, k));
            ui.text(name, st, v.x, v.y - 6.0f, TextAlign::Center);
        }
        const RectF scr = ui.screen(box);
        labels_.push_back(ItemLabel{h.id, scr.x, scr.y, scr.x + scr.w, scr.y + scr.h});
    }
    // Zeichen über Kreaturen mit Dialog wie 0x4090D0: ein Quadrat von -10 bis 10 quer und 20 bis 40 über dem
    // Kopfknochen in Modelleinheiten, gefärbt, dann dasselbe Bild pulsierend addiert.
    time_ += input.dt;
    Renderer* r = ui.renderer();
    for (const scene::ActorHit& h : hits) {
        if (h.kind != scene::ActorHit::Creature || !images_ || !r) continue;
        for (const game::Creature& c : s.population().creatures()) {
            if (c.id != h.id) continue;
            const hud::TalkIconImage icon = hud::talk_icon_image(in.talk_icon(c));
            const TextureId tex = icon.texture ? images_->atlas(icon.texture) : 0;
            if (!tex) continue;
            const float unit = float(game::kModelPixels * view.zoom);
            const RectF box{h.head_x - 10.0f * unit, h.head_y - 40.0f * unit, 20.0f * unit, 20.0f * unit};
            r->set_filter(TextureFilter::Linear);
            r->draw_sprite(tex, RectI{0, 0, 32, 32}, box, icon.color, BlendMode::Alpha);
            r->draw_sprite(tex, RectI{0, 0, 32, 32}, box, hud::talk_icon_pulse(time_, c.id), BlendMode::Additive);
        }
    }
    // Name unter dem Zeiger.
    if (hover.valid() && !in.window_open() && !in.ground_item(hover.id)) {
        std::string name;
        if (hover.kind == scene::ActorHit::Creature) {
            for (const game::Creature& c : s.population().creatures())
                if (c.id == hover.id) name = in.creature_name(c);
        } else {
            for (const game::WorldObject& o : s.population().objects())
                if (o.id == hover.id) name = in.object_name(o);
        }
        draw_label(ui, name, (hover.x0 + hover.x1) * 0.5f, hover.y0 - 22.0f * sc, 0xFFFFFFFFu, 17);
    }
}

bool InteractView::frame(Ui& ui, interact::Interaction& in, game::GameSession& s,
                         const std::vector<scene::ActorHit>& hits, const UiInput& input) {
    bool used = false;
    const float sc = ui.scale().scale;
    buttons_.clear();
    window_box_ = RectF{};
    // Meldungszeilen (InfoPlayer 0 bis 3) oben, Sprechblasen über ihrer Kreatur.
    float line_y = 120.0f;
    for (const interact::InfoLine& l : in.info_lines()) {
        const std::string t = l.literal.empty() ? in.display_text(l.key) : l.literal;
        bool over = false;
        if (l.creature) {
            for (const scene::ActorHit& h : hits)
                if (h.kind == scene::ActorHit::Creature && h.id == l.creature) {
                    const RectF v = to_virtual(ui, h.x0, h.y0 - 60.0f * sc, h.x1, h.y0 - 30.0f * sc);
                    const float wv = (std::min)(360.0f, ui.text_width(t, style_font1()) + 16.0f);
                    ui.fill(RectF{v.x + v.w * 0.5f - wv * 0.5f, v.y, wv, 26}, 0xC0000000u);
                    draw_label(ui, t, (h.x0 + h.x1) * 0.5f, h.y0 - 40.0f * sc, 0xFFFFFFFFu, 16);
                    over = true;
                }
        }
        if (!over) {
            TextStyle st = style_font1();
            st.outline = 0xFF000000u;
            ui.text(t, st, 512, line_y, TextAlign::Center);
            line_y += 22;
        }
    }
    // Ablage: Gold und Zahl der Gegenstände, nur ohne Inventar des Helden (das zeigt sonst engine/hud).
    if (!in.external_sink()) {
        TextStyle st = style_font7();
        st.size = 15;
        st.outline = 0xFF000000u;
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Gold %lld   Gegenstände %zu   Quests %zu", (long long)in.bag().gold(),
                      in.bag().items().size(), in.journal().open_count());
        ui.text(buf, st, 8, 760, TextAlign::Left, 1.0f, Anchor::BottomLeft);
    }
    if (in.window_open()) draw_window(ui, in, s, input, &used);
    return used;
}

}  // namespace sacred
