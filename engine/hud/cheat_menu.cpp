#include "hud/cheat_menu.h"

#include <cstdio>
#include <cstdlib>

#include "ui/widgets.h"

namespace sacred::hud {
namespace {

constexpr float kX = 312.0f, kW = 400.0f, kTop = 64.0f;
constexpr float kRow = 28.0f, kGap = 4.0f, kPad = 10.0f, kHead = 34.0f;
constexpr float kColW = (kW - 2 * kPad - kGap) * 0.5f;
constexpr size_t kMaxDigits = 9;
constexpr uint32_t kText = 0xFFFFFFFFu, kHover = 0xFFFFFF80u, kOn = 0xFF80FF80u, kDim = 0xFFB0B0B0u;

int64_t number(const std::string& s) {
    return s.empty() ? 0 : std::atoll(s.c_str());
}

bool contains(const RectF& r, float x, float y) {
    return r.w > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

std::string speed_text(double speed) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Speed: %gx", speed);
    return buf;
}

}  // namespace

void CheatMenu::close() {
    open_ = false;
    focus_ = 0;
    window_ = RectF{};
    slots_.clear();
}

bool CheatMenu::over(float mx, float my) const {
    return open_ && contains(window_, mx, my);
}

std::vector<CheatCommand> CheatMenu::take_commands() {
    std::vector<CheatCommand> out;
    out.swap(commands_);
    return out;
}

bool CheatMenu::target(const std::string& name, float& sx, float& sy) const {
    for (const Slot& s : slots_)
        if (s.name == name) {
            sx = s.box.x + s.box.w * 0.5f;
            sy = s.box.y + s.box.h * 0.5f;
            return true;
        }
    return false;
}

void CheatMenu::frame(Ui& ui, const UiInput& in, const Cheats& state) {
    window_ = RectF{};
    slots_.clear();
    if (!open_) return;

    // Zeilen: Titel, sechs Paare von Knöpfen, zwei Eingabezeilen, Antwortzeile, Hinweis.
    const int rows = 6 + 2;
    const float h = kHead + float(rows) * (kRow + kGap) + 2 * kRow + 2 * kPad;
    const RectF box{kX, kTop, kW, h};
    window_ = ui.screen(box);
    ui.fill(box, 0xD8000000u);
    ui.piece(21, box.x + 4, box.y - 4, box.w - 4, 6);
    ui.piece(21, box.x + 4, box.y + box.h - 3, box.w - 4, 6);
    ui.piece(34, box.x - 4, box.y, 6, box.h);
    ui.piece(34, box.x + box.w, box.y, 6, box.h);

    TextStyle st = style_font3();
    st.color = kHover;
    ui.text("Cheats", st, kX + kW * 0.5f, kTop + kPad + st.size, TextAlign::Center);

    bool hit_field = false;
    const float baseline = st.size * 0.35f;
    // Ein Knopf oder Feld: rect virtuell; liefert, ob in diesem Bild darauf gedrückt wurde.
    const auto place = [&](const std::string& name, const RectF& r, const std::string& label, uint32_t color) {
        slots_.push_back(Slot{name, ui.screen(r)});
        const bool hover = ui.hover(r);
        ui.fill(r, hover ? 0xA0604020u : 0xA0302010u);
        TextStyle s = st;
        s.color = hover && color == kText ? kHover : color;
        ui.text(label, s, r.x + r.w * 0.5f, r.y + r.h * 0.5f + baseline, TextAlign::Center);
        return hover && in.mouse_pressed;
    };
    const auto cell = [&](int col, int row) {
        return RectF{kX + kPad + float(col) * (kColW + kGap), kTop + kHead + kPad + float(row) * (kRow + kGap), kColW,
                     kRow};
    };
    const auto toggle_text = [](const char* name, bool on) { return std::string(name) + (on ? ": on" : ": off"); };
    const auto push = [&](CheatKind kind, int64_t value = 0) { commands_.push_back(CheatCommand{kind, value}); };

    if (place("god", cell(0, 0), toggle_text("Invulnerable", state.god), state.god ? kOn : kText)) push(CheatKind::God);
    if (place("kill", cell(1, 0), toggle_text("One hit kills", state.kill), state.kill ? kOn : kText))
        push(CheatKind::Kill);
    if (place("unseen", cell(0, 1), toggle_text("Enemies off", state.unseen), state.unseen ? kOn : kText))
        push(CheatKind::Unseen);
    if (place("speed", cell(1, 1), speed_text(state.speed), state.speed != 1.0 ? kOn : kText)) push(CheatKind::Speed);
    if (place("heal", cell(0, 2), "Heal", kText)) push(CheatKind::Heal);
    if (place("killall", cell(1, 2), "Kill all in sight", kText)) push(CheatKind::KillInSight);
    if (place("level", cell(0, 3), "Level up", kText)) push(CheatKind::Level);
    if (place("arts", cell(1, 3), state.arts ? "All combat arts: learned" : "All combat arts",
              state.arts ? kOn : kText))
        push(CheatKind::Arts);
    if (place("attr", cell(0, 4), "+5 attribute points", kText)) push(CheatKind::AttributePoints, 5);
    if (place("skill", cell(1, 4), "+5 skill points", kText)) push(CheatKind::SkillPoints, 5);
    if (place("gold1", cell(0, 5), "+1000 gold", kText)) push(CheatKind::Gold, 1000);
    if (place("gold2", cell(1, 5), "+100000 gold", kText)) push(CheatKind::Gold, 100000);

    // Eingabefelder: Typnummer und Gold; ein Klick setzt den Fokus, Zahlen und Rücktaste ändern, Eingabe gibt.
    const auto field = [&](int id, const char* name, const char* label, std::string& value, int row) {
        const RectF r = cell(0, row);
        slots_.push_back(Slot{name, ui.screen(r)});
        const bool hover = ui.hover(r);
        if (hover && in.mouse_pressed) {
            focus_ = id;
            hit_field = true;
        }
        ui.fill(r, focus_ == id ? 0xC0504030u : 0xA0302010u);
        TextStyle s = st;
        s.color = focus_ == id ? kHover : kText;
        ui.text(std::string(label) + ": " + value + (focus_ == id ? "_" : ""), s, r.x + 8, r.y + r.h * 0.5f + baseline,
                TextAlign::Left);
    };
    field(1, "item_field", "Item type", item_, 6);
    if (place("item_give", cell(1, 6), "Give item", kText) && !item_.empty()) push(CheatKind::Item, number(item_));
    field(2, "gold_field", "Gold", gold_, 7);
    if (place("gold_give", cell(1, 7), "Give gold", kText) && !gold_.empty()) push(CheatKind::Gold, number(gold_));
    if (in.mouse_pressed && !hit_field) focus_ = 0;

    // Tasten für das fokussierte Feld.
    if (focus_ != 0) {
        std::string& v = focus_ == 1 ? item_ : gold_;
        if (in.key_backspace && !v.empty()) v.pop_back();
        for (char c : in.typed)
            if (c >= '0' && c <= '9' && v.size() < kMaxDigits) v += c;
        if (in.key_enter && !v.empty()) push(focus_ == 1 ? CheatKind::Item : CheatKind::Gold, number(v));
    }

    TextStyle small = st;
    small.color = kDim;
    const float y = kTop + kHead + kPad + float(rows) * (kRow + kGap);
    if (!status_.empty()) {
        small.color = kHover;
        ui.text(status_, small, kX + kW * 0.5f, y + small.size, TextAlign::Center);
    }
    small.color = kDim;
    ui.text("F10 or Esc closes. Saves are marked.", small, kX + kW * 0.5f, y + kRow + small.size, TextAlign::Center);
}

}  // namespace sacred::hud
