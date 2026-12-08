#pragma once
// Was die Musik vom Spiel wissen muss: Tageszeit und Kampflage um den Helden. Das Original wägt sie je Bild aus den
// Sätzen seines Tonmanagers (0x68BEA0, docs/module-audio.md "Kampf"); die Wägung selbst steht in fight_music.cpp.
#include "game/clock.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::flow {

struct FoeSurvey {
    int engaged = 0;      // beteiligte Gegner, +0xD96
    bool threat = false;  // 0x678F80 verneint: ein Feind in der Nähe oder einer, der angreift
    int hero_level = 1;
    int difficulty = 0;  // 0 Bronze bis 4 Niobium
    int highest = 0;     // höchste Stufe im Umkreis, +0xD50
    double lead = 0;     // mittlere Stufe im Umkreis weniger die des Helden, 0 ohne Kreaturen
    // Die stärksten Feinde (Stufe = highest): wartet einer, greift einer an (läuft oder schlägt), ist der nah.
    bool top_waiting = false, top_fighting = false, top_close = false;
};

struct MusicScene {
    int day_minute = game::kNewClockMinutes;
    FoeSurvey foes;
};

// Die Kampflage der Sitzung. Liest nur: keine neuen Kampfzustände, kein Zufall.
FoeSurvey survey_foes(const game::GameSession& s);

}  // namespace sacred::flow
