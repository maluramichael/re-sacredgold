#pragma once
// Cheat-Menü im Spiel (#3747, docs/module-hud.md "Cheat-Menü"): eigenes Fenster der Engine, kein Fenster des
// Originals. F10 öffnet und schließt es, Esc schließt. Es gibt es nur mit dem Schalter -cheat-menu (Launcher, Reiter
// Try), nie im Original-Modus, nie im Autopiloten und nicht im Mehrspieler; das entscheidet der Aufrufer
// (app/game_shell.cpp), das Fenster selbst kennt nur offen und zu.
//
// Das Fenster tut nichts am Spiel: es sammelt Befehle (flow/cheats.h CheatCommand), die der Aufrufer über
// flow::apply_cheat ausführt. So bleiben Knöpfe und Wirkung getrennt und einzeln prüfbar.
//
// Eingabe wie PortalView: frame() wertet die Maus und die Tasten des Bildes aus und zeichnet (ohne Renderer nur die
// Logik). Solange das Fenster offen ist, gehören ihm Buchstaben und Zahlen (is_open), und ein Klick darüber gehört
// nicht der Welt (over).
#include <string>
#include <vector>

#include "flow/cheats.h"
#include "gfx/types.h"
#include "ui/ui.h"

namespace sacred::hud {

class CheatMenu {
public:
    bool is_open() const { return open_; }
    void open() { open_ = true; }
    void close();
    void toggle() { open_ ? close() : open(); }

    // Bedient und zeichnet das Fenster. state: Schalter und Tempo, die es anzeigt.
    void frame(Ui& ui, const UiInput& in, const Cheats& state);
    // Bildschirmpunkt über dem offenen Fenster (Stand des letzten Bilds).
    bool over(float mx, float my) const;
    // Befehle, die seit dem letzten Abholen entstanden sind.
    std::vector<CheatCommand> take_commands();
    // Zeile unter den Knöpfen (Antwort auf den letzten Befehl).
    void set_status(std::string text) { status_ = std::move(text); }
    const std::string& status() const { return status_; }

    // Mittelpunkt eines Knopfs auf dem Bildschirm (Stand des letzten Bilds), für Tests und Skripte. Namen: god, kill,
    // unseen, speed, heal, killall, level, arts, attr, skill, gold1, gold2, item_field, item_give, gold_field,
    // gold_give.
    bool target(const std::string& name, float& sx, float& sy) const;

private:
    struct Slot {
        std::string name;
        RectF box;  // Bildschirm
    };
    bool open_ = false;
    int focus_ = 0;  // 0 kein Eingabefeld, 1 Typnummer, 2 Gold
    std::string item_, gold_;
    std::string status_;
    RectF window_{};  // Bildschirm, w = 0 ohne
    std::vector<Slot> slots_;
    std::vector<CheatCommand> commands_;
};

}  // namespace sacred::hud
