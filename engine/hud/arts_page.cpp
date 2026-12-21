#include "hud/arts_page.h"

namespace sacred::hud {
namespace {

struct ClassSpots {
    int hero_class;
    int background;
    std::vector<ArtSpot> spots;
};

// Die Tabelle ist in zwei Teile geteilt, damit keine Funktion zu lang wird.
std::vector<ClassSpots> classes_low() {
    return {
        {1,
         1487,
         {{21, 44, 20},
          {1019, 116, 20},
          {20, 188, 20},
          {19, 20, 100},
          {17, 116, 100},
          {18, 212, 100},
          {15, 44, 180},
          {13, 116, 180},
          {22, 188, 180},
          {1070, 364, 20},
          {1071, 436, 20},
          {1072, 508, 20},
          {1020, 340, 100},
          {1054, 436, 100},
          {1017, 532, 100},
          {1069, 388, 180},
          {1018, 484, 180}}},
        {2,
         1490,
         {{1003, 16, 16},
          {1013, 16, 96},
          {1012, 16, 176},
          {1010, 108, 96},
          {1014, 192, 16},
          {1015, 192, 96},
          {1016, 192, 176},
          {1058, 352, 128},
          {1059, 444, 160},
          {1057, 536, 128},
          {1060, 444, 80}}},
        {3, 1493, {{5, 8, 20},    {24, 60, 70},   {23, 8, 120},   {11, 60, 170},  {2, 136, 20},
                   {25, 188, 70}, {16, 136, 120}, {26, 188, 170}, {28, 264, 20},  {29, 316, 70},
                   {1, 264, 120}, {33, 316, 170}, {27, 392, 20},  {34, 444, 70},  {35, 392, 120},
                   {4, 444, 170}, {7, 520, 20},   {30, 572, 70},  {31, 520, 120}, {32, 572, 170}}},
        {4,
         1496,
         {{1042, 32, 16},
          {1043, 32, 96},
          {1044, 32, 176},
          {1045, 96, 16},
          {1046, 124, 96},
          {1068, 160, 176},
          {1065, 176, 16},
          {1066, 204, 96},
          {1067, 240, 176},
          {1051, 464, 16},
          {1052, 428, 96},
          {1053, 400, 176},
          {1048, 544, 16},
          {1049, 508, 96},
          {1047, 480, 176},
          {1050, 548, 176}}},
    };
}

std::vector<ClassSpots> classes_high() {
    return {
        {5,
         1499,
         {{1006, 16, 44},
          {36, 16, 124},
          {1007, 94, 92},
          {38, 94, 172},
          {1008, 172, 92},
          {39, 172, 172},
          {1004, 250, 60},
          {40, 250, 140},
          {1005, 328, 44},
          {41, 328, 124},
          {1061, 406, 28},
          {42, 406, 108},
          {1062, 484, 28},
          {37, 484, 108},
          {1063, 562, 44},
          {3, 562, 124}}},
        {6,
         1502,
         {{1022, 72, 16},
          {1024, 152, 16},
          {1026, 20, 64},
          {1028, 200, 64},
          {1073, 112, 96},
          {1074, 36, 136},
          {1075, 186, 136},
          {1076, 112, 176},
          {1030, 424, 16},
          {1031, 504, 16},
          {1032, 372, 64},
          {1033, 552, 64},
          {1034, 464, 96},
          {1035, 388, 136},
          {1036, 538, 136},
          {1037, 464, 176}}},
    };
}

std::vector<ClassSpots> classes_top() {
    return {
        {8,
         1508,
         {{1089, 30, 20},
          {1083, 116, 20},
          {1084, 196, 20},
          {1078, 30, 100},
          {1079, 116, 100},
          {1080, 30, 180},
          {1082, 116, 180},
          {55, 398, 20},
          {58, 484, 20},
          {59, 564, 20},
          {56, 484, 100},
          {57, 564, 100},
          {1085, 398, 180},
          {1086, 484, 180},
          {1087, 564, 180}}},
        {9,
         1505,
         {{67, 40, 104},
          {60, 112, 74},
          {66, 184, 48},
          {62, 256, 34},
          {65, 328, 54},
          {63, 400, 60},
          {64, 472, 34},
          {1097, 136, 146},
          {1100, 208, 162},
          {1098, 280, 170},
          {1099, 352, 162},
          {1094, 424, 146}}},
    };
}

const std::vector<ClassSpots>& classes() {
    static const std::vector<ClassSpots> all = [] {
        std::vector<ClassSpots> v = classes_low();
        for (const std::vector<ClassSpots>& part : {classes_high(), classes_top()})
            v.insert(v.end(), part.begin(), part.end());
        return v;
    }();
    return all;
}

const ClassSpots* find_class(int hero_class) {
    const int key = hero_class == 7 ? 6 : hero_class;  // die Vampirin in der Nachtform hat dieselbe Seite
    for (const ClassSpots& c : classes())
        if (c.hero_class == key) return &c;
    return nullptr;
}

}  // namespace

std::vector<ArtSpot> art_page_spots(int hero_class, bool night) {
    const ClassSpots* c = find_class(hero_class);
    if (!c) return {};
    std::vector<ArtSpot> out = c->spots;
    if (c->hero_class == 6 && night) {
        // Bei Nacht stehen die Nachtkünste auf den Plätzen der Tagkünste (arts.md, Tabelle der Vampirin).
        static const uint16_t night_arts[8] = {1023, 1025, 1027, 1029, 1038, 1039, 1040, 1041};
        for (size_t i = 0; i < 8; ++i) out[i].id = night_arts[i];
    }
    return out;
}

int art_page_background(int hero_class) {
    const ClassSpots* c = find_class(hero_class);
    return c ? c->background : 0;
}

uint32_t art_page_tint(int hero_class) {
    return hero_class == 5 ? 0xcfffffffu : 0xafffffffu;
}

ArtImages art_page_images(uint16_t id) {
    const ArtImages spell = art_images(1, id);
    return spell.vivid ? spell : art_images(2, id);
}

bool art_refused(int hero_class, uint16_t id, bool night) {
    if (hero_class != 6 && hero_class != 7) return false;
    const bool day_only = id == 1022 || id == 1024 || id == 1026 || id == 1028;
    const bool night_only = id == 1025 || id == 1027 || id == 1029 || (id >= 1030 && id <= 1041);
    return night ? day_only : night_only;
}

const ArtSpot* art_spot_at(const std::vector<ArtSpot>& spots, float x, float y) {
    for (const ArtSpot& s : spots)
        if (x >= s.x && x < s.x + kArtIcon && y >= s.y && y < s.y + kArtIcon) return &s;
    return nullptr;
}

}  // namespace sacred::hud
