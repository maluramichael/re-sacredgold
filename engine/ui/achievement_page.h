#pragma once
// Liste der Erfolge im internen Menü (Karte #3344, docs/module-events.md): eine nur lesende Seite, die die Zeile
// "Erfolge anzeigen" im Reiter Spiel öffnet und an die Stelle der Reiter tritt. Sie kennt keine Spielschicht: die
// Anwendung reicht fertige Zeilen herein (Name, Text, Stand, Ziel). Bedienung wie das Menü: Pfeile und Mausrad
// blättern, Bild ab und auf (Tab) seitenweise, Esc, Enter und ein Klick auf "Schließen" gehen zurück.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "ui/ui.h"

namespace sacred {

struct AchievementRow {
    std::string title, text;
    int64_t value = 0, target = 1;
    bool unlocked = false;  // beim aktuellen Helden erreicht
    bool account = false;   // auf dem Konto irgendwann erreicht (zählt beim aktuellen Helden noch nicht)
    // Mit right eine schlichte Zeile ohne Fortschritt (Sitzungsstatistik): right steht rechts, color färbt den Namen.
    std::string right;
    uint32_t color = 0;
};

class AchievementPage {
public:
    static constexpr size_t kVisible = 12;  // Zeilen je Seite

    void open() {
        open_ = true;
        first_ = 0;
    }
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    // Zeilen und Beschriftungen für dieses Bild (der Aufrufer ruft es, solange die Seite offen ist).
    void set_rows(std::vector<AchievementRow> rows, std::string title, std::string note, std::string close_label) {
        rows_ = std::move(rows);
        title_ = std::move(title);
        note_ = std::move(note);
        close_label_ = std::move(close_label);
        clamp();
    }
    size_t first() const { return first_; }
    size_t rows() const { return rows_.size(); }
    // Blättert um n Zeilen (negativ: nach oben).
    void scroll(int n);
    // Tasten und Rad eines Bildes; true, wenn die Seite sich geschlossen hat.
    bool input(const UiInput& in, bool page_down, bool page_up, int wheel);
    // Klick auf "Schließen" (Punkt in virtuellen Pixeln); Rückgabe true schließt.
    bool click(float vx, float vy);
    // Zeichnet die Seite; liefert den Kasten in virtuellen Pixeln.
    RectF draw(Ui& ui) const;
    static RectF box();
    static RectF close_button();

private:
    void clamp();
    bool open_ = false;
    size_t first_ = 0;
    std::vector<AchievementRow> rows_;
    std::string title_, note_, close_label_;
};

}  // namespace sacred
