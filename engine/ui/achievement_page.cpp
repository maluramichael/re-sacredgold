#include "ui/achievement_page.h"

#include <algorithm>
#include <cstdio>

#include "ui/widgets.h"

namespace sacred {
namespace {

// Maße in virtuellen Pixeln (1024 x 768), dieselbe Breite und Lage wie das Menü (ui/internal_menu.cpp).
constexpr float kW = 640.0f, kX = (1024.0f - kW) * 0.5f, kTop = 70.0f, kPad = 22.0f;
constexpr float kHead = 44.0f, kRowH = 42.0f, kFoot = 64.0f;
constexpr uint32_t kText = 0xFFFFFFFFu, kDone = 0xFF80FF80u, kDim = 0xFFB0B0B0u, kHover = 0xFFFFFF80u;

TextStyle style_of(const TextStyle& base) {
    TextStyle st = base;
    st.literal = true;
    return st;
}

std::string progress_text(const AchievementRow& r) {
    char buf[64];
    const int64_t shown = std::min(r.value, r.target);
    std::snprintf(buf, sizeof(buf), "%lld / %lld", static_cast<long long>(shown), static_cast<long long>(r.target));
    return buf;
}

void draw_row(Ui& ui, const AchievementRow& r, float y) {
    const float x = kX + kPad;
    const float w = kW - 2 * kPad;
    if (!r.right.empty()) {
        TextStyle plain = style_of(style_font1());
        plain.color = r.color ? r.color : kText;
        ui.text(r.title, plain, x, y + 18);
        TextStyle sub = style_of(style_font7());
        sub.color = kDim;
        ui.text(r.text, sub, x, y + 34);
        ui.text(r.right, sub, x + w, y + 16, TextAlign::Right);
        return;
    }
    const uint32_t mark = r.unlocked ? kDone : (r.account ? 0xFF907040u : 0x60808080u);
    ui.fill(RectF{x, y + 6, 10, 10}, mark);
    TextStyle name = style_of(style_font1());
    name.color = r.unlocked ? kDone : (r.account ? kHover : kText);
    ui.text(r.title, name, x + 20, y + 18);
    TextStyle small = style_of(style_font7());
    small.color = r.unlocked ? kDone : kDim;
    ui.text(progress_text(r), small, x + w, y + 16, TextAlign::Right);
    small.color = kDim;
    ui.text(r.text, small, x + 20, y + 34);
    const float done = float(std::min<int64_t>(r.value, r.target)) / float(std::max<int64_t>(r.target, 1));
    ui.fill(RectF{x + w - 120, y + 22, 120, 3}, 0x50404040u);
    if (done > 0) ui.fill(RectF{x + w - 120, y + 22, 120 * done, 3}, r.unlocked ? kDone : 0xFFC0A040u);
}

}  // namespace

RectF AchievementPage::box() {
    return RectF{kX, kTop, kW, kHead + float(kVisible) * kRowH + kFoot};
}

RectF AchievementPage::close_button() {
    const RectF b = box();
    return RectF{b.x + b.w * 0.5f - 60, b.y + b.h - 34, 120, 24};
}

void AchievementPage::clamp() {
    const size_t last = rows_.size() > kVisible ? rows_.size() - kVisible : 0;
    first_ = std::min(first_, last);
}

void AchievementPage::scroll(int n) {
    const long to = long(first_) + n;
    first_ = size_t(std::max(0L, to));
    clamp();
}

bool AchievementPage::input(const UiInput& in, bool page_down, bool page_up, int wheel) {
    if (!open_) return false;
    if (in.key_escape || in.key_enter) {
        close();
        return true;
    }
    if (in.key_up) scroll(-1);
    if (in.key_down) scroll(1);
    if (page_up) scroll(-int(kVisible));
    if (page_down) scroll(int(kVisible));
    if (wheel != 0) scroll(-wheel * 3);
    return false;
}

bool AchievementPage::click(float vx, float vy) {
    const RectF b = close_button();
    if (open_ && vx >= b.x && vy >= b.y && vx < b.x + b.w && vy < b.y + b.h) {
        close();
        return true;
    }
    return false;
}

RectF AchievementPage::draw(Ui& ui) const {
    const RectF b = box();
    ui.fill(b, 0xE0080810u);
    ui.piece(21, b.x + 4, b.y - 4, b.w - 4, 6);
    ui.piece(21, b.x + 4, b.y + b.h - 3, b.w - 4, 6);
    ui.piece(34, b.x - 4, b.y, 6, b.h);
    ui.piece(34, b.x + b.w, b.y, 6, b.h);
    TextStyle head = style_of(style_font1());
    head.color = kHover;
    ui.text(title_, head, b.x + b.w * 0.5f, b.y + 30, TextAlign::Center);
    const size_t end = std::min(rows_.size(), first_ + kVisible);
    for (size_t i = first_; i < end; ++i) draw_row(ui, rows_[i], b.y + kHead + float(i - first_) * kRowH);
    if (rows_.size() > kVisible) {  // schmaler Balken am rechten Rand
        const float track = float(kVisible) * kRowH;
        const float h = track * float(kVisible) / float(rows_.size());
        const float y = track * float(first_) / float(rows_.size());
        ui.fill(RectF{b.x + b.w - 10, b.y + kHead + y, 4, h}, 0x80C0A040u);
    }
    TextStyle foot = style_of(style_font7());
    foot.color = kDim;
    ui.text(note_, foot, b.x + b.w * 0.5f, b.y + b.h - 44, TextAlign::Center);
    const RectF c = close_button();
    ui.fill(c, ui.hover(c) ? 0xA0604020u : 0x70403018u);
    foot.color = ui.hover(c) ? kHover : kText;
    ui.text(close_label_, foot, c.x + c.w * 0.5f, c.y + 17, TextAlign::Center);
    return b;
}

}  // namespace sacred
