#pragma once
// Toast eines erreichten Erfolgs (Karte #3344, docs/module-events.md): ein kurzes Feld oben in der Mitte, Überschrift
// "Erfolg freigeschaltet", darunter Name und Text. Mehrere zugleich laufen nacheinander. Die Zeit zählt nur das dt der
// Bilder (kein Takt der Uhr), damit Bildaufnahmen und Testläufe gleich bleiben. Im Stil der Meldungszeilen
// (app/interact_view.cpp): Schrift 1 mit schwarzer Kontur, dunkler Grund, goldener Rand der Oberfläche (Bild 21 und
// 34). Ohne Renderer (nullptr) läuft nur der Ablauf.
#include <deque>
#include <string>

namespace sacred {
class Ui;
}

namespace sacred::hud {

struct Toast {
    std::string heading, title, text;
    double age = 0;
};

class AchievementToasts {
public:
    static constexpr double kSeconds = 5.0;  // so lange steht ein Toast
    static constexpr double kFade = 0.4;     // ein- und ausblenden
    static constexpr size_t kMaxQueue = 8;   // mehr als acht wartende werden nicht gemerkt (ältere zuerst weg)

    void push(Toast t);
    void clear() { queue_.clear(); }
    bool showing() const { return !queue_.empty(); }
    size_t queued() const { return queue_.size(); }
    // Deckung des laufenden Toasts 0 bis 1 (Einblenden, Stehen, Ausblenden), 0 ohne.
    double alpha() const;
    const Toast* current() const { return queue_.empty() ? nullptr : &queue_.front(); }
    // Ein Bild: dt weiter, zeichnet das laufende Toast, wenn ui einen Renderer hat.
    void frame(Ui& ui, double dt);

private:
    std::deque<Toast> queue_;
};

}  // namespace sacred::hud
