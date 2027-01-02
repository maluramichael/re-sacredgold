#pragma once
// Fenster des Questbuchs mit den Bildern des Originals (docs/module-hud.md "Questbuch"): Reiter der Quests mit den
// Kapiteln als Lesezeichen, links die Einträge, rechts Titel und Logbuchzeilen; Reiter des Helden nur mit dem
// Kapitel der Hauptquest-Gegenstände; Reiter der gelesenen Bücher. Sofortmodus wie hud::MerchantWindow: before_hud()
// wertet die Eingabe aus und legt die Seiten an (ohne Renderer), draw() zeichnet sie. Lage in virtuellen Pixeln,
// mittig.
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"
#include "ui/text.h"

namespace sacred {
class Ui;
namespace game {
class HeroCharacter;
}
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;
class HudImages;
class ItemPictures;
struct HudInput;

// Töne (sound.pak): Auf- und Zuschlagen, Blättern (Reiter, Kapitel).
constexpr uint32_t kSoundBookClose = 7104, kSoundBookTurn = 7106;

struct QuestBookFrame {
    bool over_ui = false;
    bool click_used = false;
    bool escape_used = false;
    std::vector<uint32_t> sounds;
};

// Zeile der linken Seite.
struct QuestBookRow {
    int32_t id = 0;  // Quest bzw. Typ des Gegenstands, 0 Zierleiste
    int icon = 0;    // Bild der Tabelle, 0 keins
    float x = 0, y = 0, line = 0;
    std::vector<std::string> lines;
    uint32_t color = 0;
    bool main = false;
};

class QuestBookWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }

    bool is_open() const { return open_; }
    void reset();                   // neues Spiel oder Laden: zu, erste Seite
    void hide() { open_ = false; }  // die Weltkarte schließt das Buch
    // Vor Hud::frame: Taste L, Knopf der Leiste, Esc und Klicks; was das Buch nimmt, fehlt danach in in.
    QuestBookFrame before_hud(Ui& ui, HudInput& in, Hud& hud, const interact::Interaction& interaction,
                              game::HeroCharacter& hero);
    void draw(Ui& ui, const game::HeroCharacter& hero);

    int tab() const { return tab_; }
    int chapter() const { return chapter_[tab_]; }
    const std::vector<QuestBookRow>& rows() const { return rows_; }
    const std::vector<std::string>& title() const { return title_; }
    // Text der rechten Seite, Wörter je Zeile zusammengesetzt (Tests).
    std::vector<std::string> text() const;
    int text_pages() const { return text_pages_; }

    // Benannte Ziele für das Testskript ("click hud:NAME"): book:close, book:tab:N, book:chapter:N, book:row:N (N-ter
    // Eintrag der Seite), book:next und book:textnext (Pfeile).
    bool target(const std::string& name, const UiScale& us, float& sx, float& sy) const;

private:
    void layout(Ui& ui, const interact::Interaction& interaction, const game::HeroCharacter& hero);
    void close(QuestBookFrame& out);
    void arrow(Ui& ui, int lit, int dark, const RectF& r) const;
    bool hot(const UiScale& us, const RectF& r) const;

    const HudImages* images_ = nullptr;
    ItemPictures* pictures_ = nullptr;
    bool open_ = false;
    int tab_ = 0;  // 0 quests, 1 hero, 2 read books
    int chapter_[3] = {};
    int page_[3] = {};
    int32_t selected_[3] = {};
    int text_page_ = 0;
    float mouse_x_ = -1, mouse_y_ = -1;
    // Aufbau dieses Bilds
    std::vector<QuestBookRow> rows_;
    int pages_ = 0, text_pages_ = 0;
    uint32_t chapters_ = 0;  // Bit je Kapitel mit Einträgen
    std::vector<std::string> title_;
    std::vector<TextLine> text_;
    int32_t item_ = 0;  // Typ im Kreis der rechten Seite
};

}  // namespace sacred::hud
