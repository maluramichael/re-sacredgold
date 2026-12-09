#pragma once
// Wetter (#3713, docs/module-game.md "Wetter"): Regen, Nebel und Schnee nach den Wettereinträgen im Anhang des
// Sektors, den die Kamera zeigt. Nur Regeln und Zustand, gezeichnet wird in scene/weather_view.h. Kein Wert des
// Spiels liest das Wetter (OpenSacred docs/re/weather.md "The weather is drawn and heard only").
//
// An den Daten belegt (GOG 2.28, tests/test_weather.cpp zählt an allen Sektoren): der Anhang (Maske +4, Einträge ab +5
// zu 28 Byte, Art 0 Regen, 1 Nebel, 2 Schnee). In der Exe gelesen: die Zahlen 1,0 und 1000,0 bei 0x89066C und
// 0x890B54 und die Zahlen 0,2734375 und 0,5078125 bei 0x890940 und 0x890944.
// Aus OpenSacred docs/re/weather.md übernommen (Adressen wie 0x625290 für den Anhang, dort am Code gelesen, hier
// nicht nachgeprüft, auch wohin die Zahlen gehören): ein Zeitgeber je Art,
// geteilt von allen Sektoren, in echter Zeit; Anlauf mit dem ersten Sektor der Art; Stärke lowest + b % (highest -
// lowest + 1); Ereignis 1 beim Wechsel des Sektors setzt alle Wunschwerte auf 0; Stufen etwa 3 je Sekunde (Regen 10
// Tropfen, Schnee 20 Flocken, Nebel 1 Alpha je Schritt); Regen 30 Tropfen, Schnee 30 Flocken (höchstens 3.000) und
// Nebel 2 Alpha je Stärke; der Wind aus der Minute des Tages (0x41A4F0).
// Eigene Festlegungen: der Zufall des Wetters ist ein eigener Erzeuger (rules::Random), nicht die Tabelle der 256 Byte
// bei 0x95FA84; ein Wurf b = 0 (unendliche Zeit im Original) gibt es nicht; der Schnee hat einen eigenen Schalter
// "an" (das Original prüft das Flag des Regens und lässt ihn nie enden), siehe docs/abweichungen.md.
#include <cstdint>
#include <vector>

#include "rules/random.h"
#include "world/sectors.h"

namespace sacred::game {

enum class WeatherKind : uint8_t { Rain = 0, Fog = 1, Snow = 2 };

constexpr int kMaxFlakes = 3000;  // Schneeflocken, +0x4B4
constexpr int kMaxDrops = 3000;   // der Ton des Regens teilt durch 3.000 (0x41A6EB bis 0x41A782)

// Wind der Uhrzeit (0x41A4F0): (cos θ, sin θ) mal k in der Bodenebene der Modelle, θ = 0,0043641417 m, k = 2 |m / 1439
// - 0,5| + 0,2. Regen und Schnee nehmen k cos θ.
struct Wind {
    double cos_theta = 1, sin_theta = 0, k = 0.2;
    double x() const { return k * cos_theta; }
    double y() const { return k * sin_theta; }
};
Wind wind_at(int minute_of_day);

class Weather {
public:
    explicit Weather(uint32_t seed = 0x5741EA7u) : rng_(seed) {}

    // Die Kamera zeigt einen anderen Sektor (0x6252F1): Ereignis 1, alle Wunschwerte auf 0. entries sind die Einträge
    // des neuen Sektors, dungeon sein Verlies-Flag (dort wird nichts gezeichnet, der Ton des Regens läuft weiter).
    void enter_sector(int sector_id, const std::vector<WeatherEntry>& entries, bool dungeon);
    int sector() const { return sector_; }

    // dt Sekunden echter Zeit (die Zeitgeber laufen mit dem Leistungszähler, nicht mit der Spieluhr).
    void update(double dt);

    // Feste Stärke (0 bis 100) einer Art, die Zeitgeber und der Wechsel des Sektors ändern sie nicht (-weather).
    void force(WeatherKind kind, int value);
    // Kein Wetter, auch keines aus den Sektoren.
    void force_none();
    // Wieder nach den Sektoren.
    void release();
    bool forced() const { return mode_ != Mode::Natural; }

    int drops() const { return level_[0]; }      // 0 bis 3.000
    int fog_alpha() const { return level_[1]; }  // 0 bis 200
    int flakes() const { return level_[2]; }     // 0 bis 3.000
    int wanted_drops() const { return wanted_[0]; }
    int wanted_fog_alpha() const { return wanted_[1]; }
    int wanted_flakes() const { return wanted_[2]; }
    bool dungeon() const { return dungeon_; }
    // Ton des Regens: Tropfen / 3.000, 0 ohne Regen.
    float rain_volume() const { return float(level_[0]) / float(kMaxDrops); }
    // Läuft eine Art gerade ("an" der Zeitgeber)?
    bool on(WeatherKind k) const { return timer_[int(k)].on; }
    double timer_at(WeatherKind k) const { return timer_[int(k)].at; }
    double now() const { return now_; }

private:
    enum class Mode : uint8_t { Natural, Off, Forced };
    struct Timer {
        bool seen = false;  // 0xAD77AC: der erste Sektor dieser Art ist da
        bool on = false;
        double at = 0;  // Moment, an dem der Zeitgeber abläuft (echte Sekunden)
    };
    double roll_time(uint32_t shortest, uint32_t longest);
    static int factor(int kind) { return kind == 1 ? 2 : 30; }
    void step_levels(int steps);

    rules::Random rng_;
    Mode mode_ = Mode::Natural;
    int sector_ = -1;
    bool dungeon_ = false;
    std::vector<WeatherEntry> entries_;
    Timer timer_[3];
    int wanted_[3] = {0, 0, 0};
    int level_[3] = {0, 0, 0};
    double now_ = 0, steps_ = 0;  // steps_: Anlauf der Stufen (0xAA4548, 3 je Sekunde)
};

}  // namespace sacred::game
