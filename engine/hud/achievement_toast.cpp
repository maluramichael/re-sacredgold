#include "hud/achievement_toast.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

// Maße in virtuellen Pixeln (1024 x 768): mittig, unter dem oberen Rand.
constexpr float kWidth = 380.0f, kHeight = 64.0f, kTop = 28.0f;

uint32_t with_alpha(uint32_t argb, double a) {
    const uint32_t base = argb >> 24;
    const uint32_t out = uint32_t(std::lround(double(base) * a));
    return (out << 24) | (argb & 0x00FFFFFFu);
}

}  // namespace

void AchievementToasts::push(Toast t) {
    t.age = 0;
    queue_.push_back(std::move(t));
    while (queue_.size() > kMaxQueue)
        queue_.erase(queue_.begin() + 1);  // das laufende bleibt, das älteste wartende geht
}

double AchievementToasts::alpha() const {
    if (queue_.empty()) return 0;
    const double age = queue_.front().age;
    if (age < kFade) return age / kFade;
    if (age > kSeconds - kFade) return std::max(0.0, (kSeconds - age) / kFade);
    return 1.0;
}

void AchievementToasts::frame(Ui& ui, double dt) {
    if (queue_.empty()) return;
    queue_.front().age += dt;
    if (queue_.front().age >= kSeconds) {
        queue_.pop_front();
        if (queue_.empty()) return;
    }
    const double a = alpha();
    const Toast& t = queue_.front();
    const float x = (1024.0f - kWidth) * 0.5f;
    const RectF box{x, kTop, kWidth, kHeight};
    ui.fill(box, with_alpha(0xD0080810u, a));
    ui.piece(21, x + 4, kTop - 4, kWidth - 4, 6, with_alpha(0xFFFFFFFFu, a));
    ui.piece(21, x + 4, kTop + kHeight - 3, kWidth - 4, 6, with_alpha(0xFFFFFFFFu, a));
    ui.piece(34, x - 4, kTop, 6, kHeight, with_alpha(0xFFFFFFFFu, a));
    ui.piece(34, x + kWidth, kTop, 6, kHeight, with_alpha(0xFFFFFFFFu, a));
    TextStyle head = style_font7();
    head.literal = true;
    head.color = 0xFFFFD060u;
    head.outline = 0xFF000000u;
    TextStyle name = style_font1();
    name.literal = true;
    name.outline = 0xFF000000u;
    TextStyle body = style_font7();
    body.literal = true;
    body.color = 0xFFD0D0D0u;
    body.outline = 0xFF000000u;
    const float cx = x + kWidth * 0.5f;
    ui.text(t.heading, head, cx, kTop + 17, TextAlign::Center, float(a));
    ui.text(t.title, name, cx, kTop + 38, TextAlign::Center, float(a));
    ui.text(t.text, body, cx, kTop + 56, TextAlign::Center, float(a));
}

}  // namespace sacred::hud
