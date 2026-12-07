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

uint32_t ambient_loop(uint32_t area_music, uint8_t nature) {
    // Pilzwald, Karibik, Hölle und die Piratenkneipe nehmen die Schleife des Gebiets, egal auf welcher Natur
    // (0x696C04); alle anderen erst die der Natur.
    const bool by_area =
        area_music == 6701 || area_music == 6704 || area_music == 6706 || area_music == 6707 || area_music == 6715;
    if (!by_area) {
        // Kneipe und belagerte Dörfer nehmen auch am Tag die Nachtspalte der Natur und sonst ein eigenes Stück
        // (0x696AE1 bis 0x696BD8). Beides fehlt: die Engine hat die Nacht noch nicht, und die Belagerungen hängen an
        // Questvariablen späterer Akte.
        if (const uint32_t loop = loop_by_nature(nature)) return loop;
    }
    return loop_by_area(area_music);
}

bool area_holds_ambient(uint32_t area_music) {
    return area_music == 6504 || area_music == 6508 || area_music == 6509;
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
