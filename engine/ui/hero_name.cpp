// Bearbeiten des Heldennamens in der Heldenwahl (Frontend::edit_hero_name).
#include "ui/frontend.h"

namespace sacred {

// Höchstlänge in Zeichen (UTF-8-Codepunkte). Das Original begrenzt den Namen; 15 ist eine eigene Festlegung,
// passend zur Breite des Feldes in der Schrift der Heldenwahl (nicht an der Exe geprüft).
static const size_t kHeroNameMax = 15;

static size_t utf8_count(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

void Frontend::edit_hero_name(const UiInput& in) {
    bool changed = false;
    if (in.key_backspace && !hero_name_.empty()) {
        // letzten UTF-8-Codepunkt entfernen
        size_t i = hero_name_.size() - 1;
        while (i > 0 && (static_cast<unsigned char>(hero_name_[i]) & 0xC0) == 0x80) --i;
        hero_name_.erase(i);
        changed = true;
    }
    if (in.key_delete && !hero_name_.empty()) {  // Einfügemarke steht immer am Ende: Entf leert das Feld
        hero_name_.clear();
        changed = true;
    }
    size_t i = 0;
    while (i < in.typed.size()) {
        size_t len = 1;
        const unsigned char c = static_cast<unsigned char>(in.typed[i]);
        if (c >= 0xF0) len = 4;
        else if (c >= 0xE0) len = 3;
        else if (c >= 0xC0) len = 2;
        if (utf8_count(hero_name_) < kHeroNameMax) {
            hero_name_.append(in.typed, i, len);
            changed = true;
        }
        i += len;
    }
    if (changed) hero_name_edited_ = true;
}

}  // namespace sacred
