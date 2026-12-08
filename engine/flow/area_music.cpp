#include "flow/area_music.h"

namespace sacred::flow {
namespace {

// Natur -> Atmosphäre am Tag (Bytetabelle 0x696F50, Sprungtabelle 0x696F38).
uint32_t loop_by_nature(uint8_t nature) {
    switch (nature) {
        case 0x10:
        case 0xF0:
            return 6500;  // ATMO_DESERT
        case 0x20:
            return 6501;  // ATMO_ICE
        case 0x30:
        case 0x40:
        case 0x50:
            return 6503;  // ATMO_WOOD
        case 0x60:
            return 6502;  // ATMO_VULCANO
        case 0x80:
            return 6511;  // ATMO_DUNGEON
        default:
            return 0;
    }
}

// Natur -> Atmosphäre am Abend und in der Nacht (Bytetabelle 0x696E54, Sprungtabelle 0x696E40). Das Verlies nimmt
// hier die Nacht des Waldes.
uint32_t night_loop_by_nature(uint8_t nature) {
    switch (nature) {
        case 0x10:
        case 0xF0:
            return 6512;  // ATMO_DESERT_NIGHT
        case 0x20:
            return 6513;  // ATMO_ICE_NIGHT
        case 0x30:
        case 0x40:
        case 0x50:
        case 0x80:
            return 6515;  // ATMO_WOOD_NIGHT
        case 0x60:
            return 6514;  // ATMO_VULCANO_NIGHT
        default:
            return 0;
    }
}

// Gebiet -> Atmosphäre am Abend und in der Nacht (Bytetabelle 0x697148, Sprungtabelle 0x69712C).
uint32_t night_loop_by_area(uint32_t area_music) {
    switch (area_music) {
        case 6504:
        case 6509:
        case 6544:
        case 6550:
        case 6560:
        case 6561:
        case 6562:
        case 6701:
        case 6703:
        case 6704:
        case 6705:
            return 6515;
        case 6508:
        case 6520:
        case 6521:
        case 6522:
        case 6523:
            return 6516;  // ATMO_DUNGEON_NIGHT
        case 6510:
            return 6512;
        case 6540:
            return 6514;
        case 6563:
            return 6513;
        case 6706:
        case 6707:
            return 6713;
        default:
            return 0;
    }
}

// Gebiet -> Atmosphäre am Tag (Bytetabelle 0x697058, Sprungtabelle 0x697034).
uint32_t loop_by_area(uint32_t area_music) {
    switch (area_music) {
        case 6504:
        case 6509:
        case 6544:
        case 6550:
        case 6560:
        case 6561:
        case 6562:
        case 6705:
            return 6503;
        case 6508:
        case 6520:
        case 6521:
        case 6522:
        case 6523:
            return 6511;
        case 6510:
            return 6500;
        case 6540:
            return 6502;
        case 6563:
            return 6501;
        case 6701:
            return 6712;  // ATMO_PILZWALD
        case 6704:
        case 6715:
            return 6711;  // ATMO_KARIBIK
        case 6706:
        case 6707:
            return 6713;  // ATMO_HELL
        default:
            return 0;
    }
}

}  // namespace

uint32_t ambient_loop(uint32_t area_music, uint8_t nature, bool night) {
    // Am Abend und in der Nacht erst die Natur, sonst das Gebiet (0x696BDA, 0x696D20).
    if (night) {
        if (const uint32_t loop = night_loop_by_nature(nature)) return loop;
        return night_loop_by_area(area_music);
    }
    // Pilzwald, Karibik, Hölle und die Piratenkneipe nehmen die Schleife des Gebiets, egal auf welcher Natur
    // (0x696C04); alle anderen erst die der Natur.
    const bool by_area =
        area_music == 6701 || area_music == 6704 || area_music == 6706 || area_music == 6707 || area_music == 6715;
    if (!by_area) {
        // Kneipe und belagerte Dörfer nehmen auch am Tag die Nachtspalte der Natur und sonst ein eigenes Stück
        // (0x696AE1 bis 0x696BD8). Beides fehlt: die Kneipe nennt kein Sektor, und die Belagerungen hängen an
        // Questvariablen späterer Akte.
        if (const uint32_t loop = loop_by_nature(nature)) return loop;
    }
    return loop_by_area(area_music);
}

bool area_holds_ambient(uint32_t area_music) {
    return area_music == 6504 || area_music == 6508 || area_music == 6509;
}

uint32_t spot_loop(uint32_t area_music) {
    // Die Innenarena (6508) legt stattdessen MUSIC_DUNGEON04 auf den eigenen Strom und blendet den Friedensstrom aus
    // (0x682457 bis 0x682473); das fehlt.
    return area_music == 6504 || area_music == 6509 ? area_music : 0;
}

uint32_t fight_track(int kind, uint32_t area_music, rules::Random& random) {
    if (area_music == 6703) return 6709;  // MUSIC_FIGHT_NUKNUK
    if (area_music == 6704) return 6708;  // MUSIC_FIGHT_KARIBIK
    if (area_music == 6510) {             // Wüste: MUSIC_FIGHT05 bis 10
        const uint32_t desert[6] = {6534, 6535, 6564, 6537, 6565, 6536};
        return desert[random.below(6)];
    }
    const bool odd = random.below(9) % 2 != 0;
    if (kind == 0) return odd ? 6530 : 6534;  // FIGHT01, FIGHT05
    if (kind == 1) return odd ? 6533 : 6535;  // FIGHT04, FIGHT06
    return odd ? 6531 : 6532;                 // FIGHT02, FIGHT03
}

float track_factor(uint32_t id) {
    if (id >= 6570 && id <= 6585) return 0.7f;  // JINGLE_FIGHT_OVER01 bis 16
    switch (id) {
        case 6500:
            return 0.9f;
        case 6512:
            return 0.85f;
        case 6504:
            return 0.6f;
        case 6509:
            return 0.7f;
        case 6510:
        case 6550:
        case 6562:
            return 0.7f;
        case 6560:
            return 0.85f;  // MUSIC_WOOD01, das Gebiet des Startsektors
        case 6602:
            return 0.75f;
        case 6701:
        case 6702:
        case 6705:
            return 0.8f;
        case 6703:
        case 6706:
        case 6707:
            return 0.6f;
        case 6704:
        case 6714:
        case 6716:
        case 6518:
        case 6549:
            return 0.5f;
        case 6715:
            return 0.35f;
        case 6530:
        case 6535:
        case 6536:
        case 6537:
        case 6564:
        case 6565:
        case 6569:
            return 0.8f;
        case 6531:
        case 6708:
        case 6709:
            return 0.7f;
        case 6532:
        case 6533:
            return 0.65f;
        default:
            return 1.0f;
    }
}

}  // namespace sacred::flow
