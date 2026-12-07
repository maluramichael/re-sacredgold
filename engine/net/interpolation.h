#pragma once
// Glättung der Lagen fremder Helden (Paket net): Lagen kommen etwa 20-mal je Sekunde mit der Uhr des Absenders
// und schwankender Laufzeit. Gezeigt wird die Lage von "jetzt minus delay" in der Uhr des Absenders, linear
// zwischen den beiden umgebenden Proben. Die Uhr des Absenders wird über den kleinsten beobachteten Abstand
// zwischen Empfangszeit und Absenderzeit an die eigene gebunden (die schnellste Probe hatte die kürzeste Laufzeit);
// der Abstand darf langsam wachsen, wenn die Laufzeit steigt. Eigene Festlegung (docs/module-net.md "Glättung").
#include <cstdint>
#include <deque>

#include "net/protocol.h"

namespace sacred::net {

class StateBuffer {
public:
    // sender_ms: Uhr des Absenders (läuft über, wird hier fortgezählt); now: eigene Zeit in Sekunden.
    void push(uint32_t sender_ms, const HeroNetState& s, double now);
    // Geglättete Lage zur eigenen Zeit now. false, solange keine Probe da ist. speed: Einheiten je Sekunde
    // zwischen den umgebenden Proben (für die Gangart der Figur).
    bool sample(double now, HeroNetState* out, double* speed = nullptr) const;
    bool empty() const { return samples_.empty(); }
    double last_receive() const { return last_recv_; }
    size_t size() const { return samples_.size(); }
    void clear();

    double delay = 0.10;         // Sekunden hinter der neuesten Probe
    double snap_distance = 800;  // größerer Sprung zwischen zwei Proben: sofort springen (Teleport)

private:
    struct Sample {
        double t;  // Absenderzeit in Sekunden
        HeroNetState s;
    };
    std::deque<Sample> samples_;
    bool have_ms_ = false;
    uint32_t last_ms_ = 0;
    double sender_s_ = 0;
    double offset_ = 0;  // eigene Zeit minus Absenderzeit
    double last_recv_ = -1;
};

}  // namespace sacred::net
