#include "hud/help_screens.h"

#include <algorithm>
#include <string>

#include "hud/hud_images.h"
#include "ui/text.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

constexpr float kLine = 20, kPad = 4;

// The texts break their lines with the mark <n>, TextPainter::wrap does at the end of a line.
std::string with_line_ends(std::string text) {
    const std::string mark = "<n>";
    for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at))
        text.replace(at, mark.size(), "\n");
    return text;
}

}  // namespace

// Places and text numbers as the seven lists of 0x75B4F0 (text numbers at 0x9EC534 to 0x9EC5C4) hold them.
const std::vector<HelpText>& help_texts(HelpScreen screen) {
    static const std::vector<HelpText> screens[] = {
        // World
        {{300, 100, 310, 9900}, {700, 270, 270, 9901}, {10, 270, 270, 9904}},
        // Inventory
        {{20, 80, 180, 9900},
         {215, 20, 430, 9920},
         {215, 135, 430, 9921},
         {140, 450, 440, 9922},
         {215, 220, 430, 9923},
         {40, 625, 170, 9925},
         {670, 450, 230, 9926},
         {60, 730, 250, 9927},
         {720, 730, 250, 9928}},
        // Smith
        {{300, 600, 310, 9900}, {150, 60, 300, 9945}, {150, 200, 300, 9946}, {460, 250, 280, 9947}},
        // ComboMaster
        {{300, 600, 310, 9900},
         {80, 50, 210, 9930},
         {350, 300, 250, 9931},
         {80, 130, 420, 9932},
         {100, 420, 510, 9933},
         {100, 520, 510, 9934}},
        // Trade
        {{300, 600, 310, 9900},
         {150, 45, 220, 9940},
         {200, 150, 250, 9941},
         {200, 420, 250, 9942},
         {750, 380, 300, 9943}},
        // Map
        {{250, 100, 310, 9900},
         {350, 200, 300, 9950},
         {50, 200, 250, 9951},
         {700, 200, 250, 9952},
         {100, 600, 300, 9953},
         {600, 680, 200, 9954}},
        // RuneExchange
        {{300, 600, 310, 9900}, {30, 270, 350, 9976}, {30, 100, 350, 9971}, {430, 280, 250, 9972}},
    };
    return screens[size_t(screen)];
}

void draw_help(Ui& ui, const GameData& gd, HelpScreen screen) {
    if (!ui.renderer()) return;
    const TextStyle style = style_font1();
    const float scale = ui.scale().scale;
    for (const HelpText& t : help_texts(screen)) {
        const std::vector<TextLine> lines =
            ui.painter().wrap(with_line_ends(gd.texts.text_by_number(t.number)), style, scale, t.width * scale);
        const float height = kLine * float(lines.size()) + 2 * kPad;
        // The lowest boxes of the original start close to the edge: with our line height they move up to fit.
        const float top = (std::min)(t.y, 768 - height);
        fill_rect(ui, RectF{t.x - kPad, top, t.width + 2 * kPad, height}, Anchor::Center, 0xc0000000u);
        const RectF at = ui.scale().place(RectF{t.x, top + kPad + kLine * 0.75f, 0, 0}, Anchor::Center);
        ui.painter().draw_lines(ui.renderer(), lines, style, scale, at.x, at.y, kLine * scale, t.width * scale, false);
    }
}

}  // namespace sacred::hud
