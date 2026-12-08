#include "hud/hud_layout.h"

#include <cmath>

namespace sacred::hud {

Anchor panel_anchor(Panel p) {
    switch (p) {
        case Panel::Bar:
            return Anchor::Bottom;
        case Panel::Column:
            return Anchor::TopRight;
        case Panel::Backpack:
            return Anchor::BottomLeft;
        case Panel::Equipment:
            return Anchor::BottomRight;
        case Panel::Stats:
            return Anchor::TopRight;
        case Panel::Merchant:
            return Anchor::TopLeft;
        case Panel::Book:
            return Anchor::Center;
    }
    return Anchor::Center;
}

void to_panel(const UiScale& us, Panel p, float sx, float sy, float& vx, float& vy) {
    // Umkehrung von UiScale::place: Bezugspunkt der Gruppe auf dem Schirm und in der virtuellen Fläche.
    const RectF origin = us.place(RectF{0, 0, 0, 0}, panel_anchor(p));
    vx = (sx - origin.x) / us.scale;
    vy = (sy - origin.y) / us.scale;
}

void panel_center(const UiScale& us, Panel p, const RectF& v, float& sx, float& sy) {
    const RectF s = us.place(v, panel_anchor(p));
    sx = s.x + s.w * 0.5f;
    sy = s.y + s.h * 0.5f;
}

bool panel_contains(const UiScale& us, Panel p, const RectF& v, float sx, float sy) {
    const RectF s = us.place(v, panel_anchor(p));
    return sx >= s.x && sx < s.x + s.w && sy >= s.y && sy < s.y + s.h;
}

int bar_slots(int level) {
    if (level >= 30) return 5;
    if (level >= 16) return 4;
    if (level >= 8) return 3;
    if (level >= 2) return 2;
    return 1;
}

RectF weapon_slot(int i, int n) {
    return RectF{394.0f + 66.0f * float(i - n), 691, 64, 64};
}
RectF art_slot(int i) {
    return RectF{640.0f + 66.0f * float(i), 691, 64, 64};
}

RectF bar_button(BarButton b) {
    switch (b) {
        case BarButton::Inventory:
            return RectF{399, 705, 34, 34};
        case BarButton::Options:
            return RectF{434, 729, 34, 34};
        case BarButton::Map:
            return RectF{558, 729, 34, 34};
        case BarButton::Book:
            return RectF{594, 705, 34, 34};
        case BarButton::Collect:
            return RectF{496, 743, 36, 26};
        default:
            return RectF{};
    }
}

int bar_button_image(BarButton b, bool down) {
    switch (b) {
        case BarButton::Inventory:
            return down ? 88 : 87;
        case BarButton::Options:
            return down ? 90 : 89;
        case BarButton::Map:
            return down ? 92 : 91;
        case BarButton::Book:
            return down ? 94 : 93;
        case BarButton::Collect:
            return down ? 135 : 134;
        default:
            return 0;
    }
}

uint32_t bar_button_text(BarButton b) {
    switch (b) {
        case BarButton::Inventory:
            return 9907;
        case BarButton::Options:
            return 9908;
        case BarButton::Map:
            return 9910;
        case BarButton::Book:
            return 9911;
        case BarButton::Collect:
            return 9909;
        default:
            return 0;
    }
}

RectF potion_slot(int k) {
    static const float xy[5][2] = {{435, 667}, {465, 653}, {497, 649}, {530, 653}, {560, 667}};
    if (k < 0 || k > 4) return RectF{};
    return RectF{xy[k][0], xy[k][1], 32, 32};
}

int potion_image(int k, bool filled) {
    static const int img[5] = {176, 179, 177, 178, 180};
    if (!filled || k < 0 || k > 4) return 175;
    return img[k];
}

RectF bar_mouse_area(int n) {
    const float x0 = 384.0f - 80.0f * float(n), x1 = 640.0f + 80.0f * float(n);
    return RectF{x0, 676, x1 - x0, 92};
}

int rail_pieces(int n, uint32_t seed, RailPiece* out, int max) {
    int count = 0;
    auto add = [&](int image, float x, float y) {
        if (count < max) out[count] = RailPiece{image, x, y};
        ++count;
    };
    uint32_t s = seed ? seed : 1;
    auto coin = [&]() {  // eigener kleiner Zufall statt rand() des Originals
        s = s * 1103515245u + 12345u;
        return (s >> 16) & 1u;
    };
    const float left = 362.0f - 66.0f * float(n);
    add(5, left, 747);
    for (int xi = int(left) + 103; xi < 397; xi += 100) {
        const float x = float(xi);
        if (coin())
            add(7, x, 750);
        else
            add(6, x, 749);
    }
    const float right = 570.0f + 64.0f * float(n);
    add(8, right, 747);
    for (int xi = int(right) - 64; xi > 532; xi -= 100) add(coin() ? 10 : 9, float(xi), 748);
    return count;
}

int ring_grey_rows(float f) {
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    return int(std::floor((108.0f - 11.0f) * (1.0f - f) + 11.0f));
}

int exp_fill_width(float e) {
    if (e < 0) e = 0;
    if (e > 1) e = 1;
    return int(std::floor(73.0f * e));
}

RectF grid_cell(int x, int y) {
    return RectF{kGridX + kCell * float(x), kGridY + kCell * float(y), kCell, kCell};
}

bool grid_cell_at(float vx, float vy, int& cx, int& cy) {
    if (!(vx > kGridX && vx < kGridX + kCell * 20 && vy > kGridY && vy < kGridY + kCell * 8)) return false;
    cx = int((vx - kGridX) / kCell);
    cy = int((vy - kGridY) / kCell);
    return true;
}

float held_offset(int cells) {
    return cells % 2 == 0 ? 8.0f * float(cells) : 16.0f * float(cells) - 16.0f;
}

namespace {

// Gruppen der Klassen in der Tabelle von inventory.md §4.
enum Group { kG_Sera, kG_Glad, kG_Mage, kG_Dark, kG_Dwarf, kG_None };
Group group_of(int hero_class) {
    switch (hero_class) {
        case 1:
            return kG_Sera;
        case 2:
            return kG_Glad;
        case 3:
        case 5:
            return kG_Mage;
        case 4:
        case 6:
        case 7:
        case 9:
            return kG_Dark;
        case 8:
            return kG_Dwarf;
        default:
            return kG_None;
    }
}

struct XY {
    float x, y;  // -1: kein Platz
};
// Ecken der Rahmen im Fenster (x, y) je Platz und Gruppe: Seraphim, Gladiator, Magier/Waldelfe,
// Dunkelelf/Vampirin/Dämonin, Zwerg.
const XY kSlots[18][5] = {
    {{96, 6}, {96, 6}, {96, 6}, {96, 6}, {96, 6}},                 // 0 Helm
    {{16, 80}, {96, 80}, {96, 80}, {96, 80}, {96, 80}},            // 1 Rüstung
    {{176, 186}, {176, 186}, {176, 218}, {176, 218}, {96, 186}},   // 2 Gürtel
    {{96, 186}, {16, 186}, {16, 186}, {16, 186}, {16, 186}},       // 3 Stiefel
    {{-1, -1}, {16, 146}, {16, 146}, {16, 146}, {16, 146}},        // 4 Handschuhe
    {{16, 186}, {16, 76}, {16, 76}, {16, 76}, {-1, -1}},           // 5 Arme
    {{208, 74}, {192, 82}, {176, 82}, {192, 82}, {176, 138}},      // 6 Amulett
    {{-1, -1}, {-1, -1}, {208, 82}, {-1, -1}, {208, 138}},         // 7 Amulett 2
    {{208, 112}, {176, 120}, {176, 120}, {176, 120}, {176, 172}},  // 8 Ring 1
    {{208, 148}, {208, 120}, {208, 120}, {208, 120}, {208, 172}},  // 9 Ring 2
    {{-1, -1}, {-1, -1}, {176, 158}, {176, 158}, {176, 206}},      // 10 Ring 3
    {{-1, -1}, {-1, -1}, {208, 158}, {208, 158}, {208, 206}},      // 11 Ring 4
    {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}},            // 12 linke Hand
    {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}},            // 13 rechte Hand
    {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {176, 6}},            // 14 Kanone
    {{176, 6}, {176, 6}, {-1, -1}, {176, 6}, {16, 76}},            // 15 Schulter
    {{-1, -1}, {96, 186}, {96, 186}, {96, 186}, {-1, -1}},         // 16 Beinschienen
    {{96, 80}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}},            // 17 Flügel
};

}  // namespace

int equip_slot_image(int hero_class, int slot) {
    switch (slot) {
        case 0:
            return 146;
        case 1:
            return 147;
        case 2:
            return (hero_class == 1 || hero_class == 2) ? 148 : 149;
        case 3:
            return 150;
        case 4:
            return 151;
        case 5:
            return 152;
        case 6:
        case 7:
            return 153;
        case 8:
        case 9:
        case 10:
        case 11:
            return 155;
        case 14:
            return 1611;
        case 15:
            return 162;
        case 16:
            return 163;
        case 17:
            return 164;
        default:
            return 0;
    }
}

RectF equip_slot(int hero_class, int slot) {
    const Group g = group_of(hero_class);
    if (g == kG_None || slot < 0 || slot >= 18) return RectF{};
    const XY p = kSlots[slot][g];
    if (p.x < 0) return RectF{};
    float w = 64, h = 64;
    switch (equip_slot_image(hero_class, slot)) {
        case 147:
        case 1611:
            h = 96;
            break;
        case 149:
        case 151:
            h = 32;
            break;
        case 153:
        case 155:
            w = h = 32;
            break;
        case 164:
            w = h = 96;
            break;
        default:
            break;
    }
    return RectF{kEquipmentWindow.x + p.x, kEquipmentWindow.y + p.y, w, h};
}

const char* equip_slot_text(int slot) {
    switch (slot) {
        case 0:
            return "UI_SLOT_HELMET";
        case 1:
            return "UI_SLOT_ARMOR";
        case 2:
            return "UI_SLOT_BELT";
        case 3:
            return "UI_SLOT_BOOTS";
        case 4:
            return "UI_SLOT_GLOVES";
        case 5:
            return "UI_SLOT_BRACERS";
        case 6:
        case 7:
            return "UI_SLOT_AMULETT";
        case 8:
        case 9:
        case 10:
        case 11:
            return "UI_SLOT_RING";
        case 14:
            return "UI_SLOT_CANON";
        case 15:
            return "UI_SLOT_SHOULDER";
        case 16:
            return "UI_SLOT_GREAVES";
        case 17:
            return "UI_SLOT_WINGS";
        default:
            return "";
    }
}

}  // namespace sacred::hud
