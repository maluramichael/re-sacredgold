#pragma once
// Tempo des Schaufensters (sacred.exe -showcase, docs/durchspielen.md, re-playbook Handbuch Abschnitt 31), ohne Fenster
// und ohne eigene Uhr. Die Logik läuft immer mit festen Schritten von 1/60 s; das Tempo sagt nur, wie lange nach einem
// Bild gewartet und welches Bild gezeichnet wird. + und - verdoppeln und halbieren, über 128x folgt "max" (ungebremst).
// Filme (Logos, Intro, Kapitelfilme) laufen ohne Ton mindestens 16x. Mit Ton gibt es weder Tasten noch Zeitraffer.
#include <string>

namespace sacred::flow {

constexpr int kMaxShowcaseSpeed = 128;
constexpr int kShowcaseUnlocked = 2 * kMaxShowcaseSpeed;  // "max": die Stufe darüber, ohne Warten
constexpr int kShowcaseFilmSpeed = 16;                    // Mindesttempo in Filmen
constexpr int kShowcaseThinSpeed = 4;                     // ab hier wird nicht mehr jedes Bild gezeichnet
// Dann liegen zwischen dem Ende eines Bildes und dem nächsten mindestens kShowcaseDrawGap Sekunden und mindestens
// das Doppelte dessen, was das Bild gekostet hat (höchstens kShowcaseMaxDrawGap): das Zeichnen nimmt höchstens ein
// Drittel der Zeit. Ab Beginn gemessen sperrte die Pause nichts, sobald ein Bild länger als sie dauert (hier 9 bis
// 17 ms in 1024x768), und jedes Tempo bliebe bei etwa 1x stehen.
constexpr double kShowcaseDrawGap = 0.007;
constexpr double kShowcaseMaxDrawGap = 0.25;

// -showcase-speed: "1" bis "128" oder "max"; false, wenn es das nicht ist.
bool parse_showcase_speed(const std::string& text, int& out);
// Nächste Stufe nach + (direction > 0) bzw. -: 1, 2, 4 bis 128, darüber kShowcaseUnlocked.
int showcase_speed_step(int speed, int direction);
// "4x" bzw. "max".
std::string showcase_speed_caption(int speed);

class ShowcaseTempo {
public:
    explicit ShowcaseTempo(int speed = 1, bool sound = false) : speed_(speed), sound_(sound) {}
    int speed() const { return speed_; }
    // Tastendrücke seit dem letzten Bild: je + eins hinauf, je - eins hinunter. Mit Ton wirkungslos.
    void press(int steps);
    // Ob dieses Bild gezeichnet wird. now: Wanduhr in Sekunden. film: Logos oder Film. ended: der Lauf ist zu Ende,
    // das Schlussbild läuft in Echtzeit. forced: Eingabe, Blick des Autopiloten oder Bildaufnahme.
    // Vor dem Bild fragen; wait_until nach dem Bild misst, was es gekostet hat.
    bool draws(double now, bool film, bool ended, bool forced);
    // Nach dem Bild: bis zu diesem Stand der Wanduhr warten.
    double wait_until(double now, bool film, bool ended);

private:
    int effective(bool film, bool ended) const;
    int speed_;
    bool sound_;
    double due_ = 0;     // wann das nächste Bild dran ist
    double began_ = -1;  // Beginn des laufenden gezeichneten Bildes, -1: keins
    double next_ = 0;    // ab wann wieder gezeichnet wird
};

}  // namespace sacred::flow
