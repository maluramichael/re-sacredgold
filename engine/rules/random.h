#pragma once
// Zufall wie im Original: Sacred.exe 2.28 ruft für Kampf, Beute und KI die rand()-Funktion der statisch
// gebundenen Microsoft-Laufzeit (_rand bei 0x849B40, in Ghidra 12.1.4 selbst gelesen): je Faden ein Zustand
// (Fadenblock +0x14), Zustand = Zustand * 0x343FD + 0x269EC3 (mod 2^32), Rückgabe (Zustand >> 16) & 0x7FFF,
// also 0..32767. Das Spiel setzt den Startwert mit time() beim Start und beim Anlegen der Engine (OpenSacred
// items.md: 0x815FC7, 0x60ACA9), feste Startwerte nur bei Truhen und Sprüchen.
//
// Eigener Zustand statt der globalen rand(): jede Regelrechnung bekommt ihren Zufall als Argument, damit Tests
// und Spielstände reproduzierbar sind (gleicher Startwert, gleiche Folge, gleiches Ergebnis wie das Original,
// soweit die Aufrufreihenfolge gleich ist). Die Muster below/range/chance sind die, die die Quellen für die
// Formeln nennen (docs/module-rules.md "Zufall"); wo eine Formel ein anderes Muster braucht, steht es dort.
#include <cstdint>

namespace sacred::rules {

class Random {
public:
    static constexpr uint32_t kMultiplier = 0x343FD;   // 214013
    static constexpr uint32_t kIncrement = 0x269EC3;   // 2531011
    static constexpr int kMax = 0x7FFF;                // RAND_MAX

    explicit Random(uint32_t seed = 1) : state_(seed) {}

    void seed(uint32_t s) { state_ = s; }
    uint32_t state() const { return state_; }

    // Ein rand()-Aufruf: 0..32767.
    int next() {
        state_ = state_ * kMultiplier + kIncrement;
        return static_cast<int>((state_ >> 16) & 0x7FFF);
    }

    // rand() % n, für n <= 0 ohne Aufruf 0 (das Original prüft n vor dem Teilen, wo es n == 0 geben kann).
    int below(int n) { return n > 0 ? next() % n : 0; }

    // lo + rand() % (hi - lo + 1); bei hi <= lo ohne Aufruf lo.
    int range(int lo, int hi) { return hi > lo ? lo + next() % (hi - lo + 1) : lo; }

    // R(a, b) des Spiels (0x443B20, OpenSacred items.md): negatives a wird 0, negatives b 1, vertauschte Grenzen
    // werden getauscht, gleiche Grenzen ohne Wurf, sonst low + rand() % (high - low + 1).
    int roll(int a, int b) {
        if (a < 0) a = 0;
        if (b < 0) b = 1;
        if (a > b) {
            const int t = a;
            a = b;
            b = t;
        }
        return a == b ? a : a + next() % (b - a + 1);
    }

    // rand() % 100 < percent.
    bool chance(int percent) { return next() % 100 < percent; }

    // rand() % 1000 < permille (Promille-Würfe der Beute, docs/module-rules.md "Beute").
    bool chance_permille(int permille) { return next() % 1000 < permille; }

    // rand() / 32767.0 als Gleitkommawurf in [0, 1].
    float unit() { return static_cast<float>(next()) / static_cast<float>(kMax); }

private:
    uint32_t state_;
};

}  // namespace sacred::rules
