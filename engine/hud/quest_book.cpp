#include "hud/quest_book.h"

#include <algorithm>
#include <cstdio>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "interact/interaction.h"
#include "ui/ui.h"

// Lage und Farben nach OpenSacred docs/re/questbook.md (cUI_Diary 0x6AE880), die Bilder selbst aus der Tabelle
// 0x9ECEB0 gelesen; Einzelheiten und Beleglage in docs/module-hud.md "Questbuch".
namespace sacred::hud {
namespace {

const Anchor kA = Anchor::Center;
const RectF kWindow{128, 64, 768, 576};
const RectF kClose{861, 129, 34, 34};
const RectF kListPrev{156, 581, 32, 32}, kListNext{444, 581, 32, 32};
const RectF kTextPrev{540, 581, 32, 32}, kTextNext{828, 581, 32, 32};
constexpr float kListTop = 196, kListWidth = 284, kListEnd = 334, kOrnament = 25, kStep = 20, kTextBottom = 548;
constexpr uint32_t kRed = 0xff990000u, kInk = 0xff000033u, kEnded = 0xff3f3f3fu, kSelected = 0xff000066u,
                   kHover = 0xff000099u;
constexpr int kChapters = 7, kItemChapter = 4;
// Lesezeichen je Kapitel: Bild und helles Bild (0x9E075C).
constexpr int kMarks[kChapters][2] = {{1181, 1186}, {1182, 1187}, {1183, 1188}, {1185, 1190},
                                      {1184, 1189}, {1229, 1233}, {1230, 1234}};
constexpr int kItemMark[2] = {1212, 1196};
// The tab of the read books has five chapters: their bookmarks (0x9E075C) and titles (0x9E07CC).
constexpr int kBookChapters = 5;
constexpr int kBookMarks[kBookChapters][2] = {{1202, 1207}, {1203, 1208}, {1204, 1209}, {1205, 1210}, {1195, 1201}};
constexpr uint32_t kBookChapterText[kBookChapters] = {9021, 9020, 9022, 9023, 9024};
constexpr int kTabs = 3, kHeroTab = 1, kBookTab = 2, kInfoTabImage = 1468, kQuestTabImage = 1469;

TextStyle book_font(int entry, uint32_t color) {
    TextStyle s;
    s.face = original_font_face(entry);
    s.size = float(original_font_pixels(entry));
    s.color = color;
    return s;
}

// Der Reiter steht über dem Pergament: nur dieser Teil ist zu sehen und zu treffen.
RectF tab_rect(int i, bool selected) {
    const float y = selected ? 72.0f : 96.0f;
    return RectF{164.0f + 72.0f * float(i), y, 64, 128 - y};
}

RectF mark_rect(int c) {
    return c < 5 ? RectF{86, 184.0f + 80.0f * float(c), 64, 64} : RectF{866, 184.0f + 80.0f * float(c - 5), 64, 64};
}

// Bild des Reiters des Helden nach seinem Typ (0x6AF250).
int hero_tab_image(int hero_class) {
    switch (hero_class) {
        case 2:
            return 1464;
        case 3:
            return 1467;
        case 4:
            return 1470;
        case 5:
            return 1465;
        case 6:
        case 7:
            return 1466;
        case 8:
            return 1473;
        case 9:
            return 1472;
        default:
            return 1463;
    }
}

std::string joined(const TextLine& l) {
    std::string s;
    for (const TextWord& w : l.words) s += (s.empty() ? "" : " ") + w.text;
    return s;
}

std::vector<std::string> wrapped(Ui& ui, const std::string& s, const TextStyle& st, float width) {
    std::vector<std::string> out;
    const float k = ui.scale().scale;
    for (const TextLine& l : ui.painter().wrap(s, st, k, width * k)) out.push_back(joined(l));
    return out;
}

// Eintrag eines Kapitels: eine Quest oder ein Gegenstand.
struct Entry {
    int32_t id = 0;
    std::string title;
    int icon = 0;
    bool main = false, ended = false;
    std::vector<std::string> paragraphs;
};

}  // namespace

void QuestBookWindow::reset() {
    open_ = false;
    tab_ = text_page_ = 0;
    for (int t = 0; t < kTabs; ++t) chapter_[t] = page_[t] = selected_[t] = 0;
    rows_.clear();
    title_.clear();
    text_.clear();
}

void QuestBookWindow::close(QuestBookFrame& out) {
    open_ = false;
    out.sounds.push_back(kSoundBookClose);
}

bool QuestBookWindow::hot(const UiScale& us, const RectF& r) const {
    return mouse_x_ >= 0 && mouse_y_ >= 0 && panel_contains(us, Panel::Book, r, mouse_x_, mouse_y_);
}

void QuestBookWindow::layout(Ui& ui, const interact::Interaction& interaction, const game::HeroCharacter& hero) {
    const interact::QuestJournal& journal = interaction.journal();
    std::vector<Entry> entries;
    chapters_ = 0;
    if (tab_ == 0) {
        // Einträge mit Titel in der Reihenfolge des Buchs, je Kapitel (0x6B07E0).
        for (const interact::QuestRecord* q : journal.accepted()) {
            if (q->title_key.empty()) continue;
            const int c = q->chapter > 0 ? q->chapter - 1 : 0;
            if (c >= kChapters) continue;
            chapters_ |= 1u << c;
            if (c != chapter_[0]) continue;
            Entry e;
            e.id = q->id;
            e.title = interaction.display_text(q->title_key);
            e.main = q->main_quest();
            e.ended = q->state != interact::QuestState::Open;
            const int state = q->state == interact::QuestState::Lost ? 1 : e.ended ? 2 : 0;
            e.icon = (e.main ? 1174 : 1178) + state;  // läuft, verloren, gewonnen (0x496 bzw. 0x49A)
            // Erste Zeile, dann die übrigen ohne Wiederholung untereinander, höchstens neun.
            for (size_t i = 0; i < q->line_keys.size() && e.paragraphs.size() < 9; ++i) {
                const std::string line = interaction.display_text(q->line_keys[i]);
                const auto from = e.paragraphs.begin() + (e.paragraphs.empty() ? 0 : 1);
                if (i == 0 || std::find(from, e.paragraphs.end(), line) == e.paragraphs.end())
                    e.paragraphs.push_back(line);
            }
            entries.push_back(std::move(e));
        }
    } else if (tab_ == kBookTab) {
        // Read books by the chapter of their type, in the order of reading (0x6B04B0). The title is the text of the
        // type's book_text, the book itself the text after it (0x43AEB0).
        std::vector<std::pair<int, Entry>> books;
        for (const uint32_t type : hero.inventory().read_books()) {
            if (type >= hero.data().items.size()) continue;
            const auto& row = hero.data().items[type];
            const int c = row.raw[0x62];
            if (!row.book_text() || c >= kBookChapters) continue;
            chapters_ |= 1u << c;
            Entry e;
            e.id = int32_t(type);
            e.title = res_text(hero.data(), row.book_text());
            e.paragraphs.push_back(res_text(hero.data(), row.book_text() + 1));
            books.emplace_back(c, std::move(e));
        }
        // Own choice: an empty chapter gives way to the first one with a book.
        if (chapters_ && !(chapters_ & (1u << chapter_[kBookTab])))
            for (int c = kBookChapters - 1; c >= 0; --c)
                if (chapters_ & (1u << c)) chapter_[kBookTab] = c;
        for (auto& [c, e] : books)
            if (c == chapter_[kBookTab]) entries.push_back(std::move(e));
    } else {
        // Titel ist der Text des Namensschlüssels, ohne ihn der Name des Typs (0x6B0E00).
        for (const interact::QuestItem& i : journal.items()) {
            Entry e;
            e.id = i.type;
            e.title = interaction.display_text(i.key);
            if (e.title.empty()) e.title = hero.data().weapon_name(uint32_t(i.type));
            entries.push_back(std::move(e));
            chapters_ |= 1u << kItemChapter;
        }
    }

    // Linke Seite: Zeilen auf Seiten verteilen; die Zierleiste beginnt jede Seite der Quests (0x6B1D90).
    const float k = ui.scale().scale;
    std::vector<std::vector<QuestBookRow>> pages;
    float y = 0;
    bool last_main = false;
    for (const Entry& e : entries) {
        const bool fresh = pages.empty() || y - kListTop >= kListEnd;
        if (fresh) {
            pages.emplace_back();
            y = kListTop;
        }
        if (tab_ == 0 && (fresh || (e.main && !last_main))) {
            QuestBookRow o;
            o.x = 151;
            o.y = y;
            pages.back().push_back(o);
            y += kOrnament;
        }
        last_main = e.main;
        const TextStyle st = book_font(e.main ? 5 : 1, kInk);
        QuestBookRow row;
        row.id = e.id;
        row.icon = e.icon;
        row.main = e.main;
        row.x = tab_ == 0 && !e.main ? 200.0f : 184.0f;
        row.y = y;
        row.line = float(ui.painter().font(st, k).line_height()) / k;
        row.lines = wrapped(ui, e.title, st, kListWidth);
        row.color = e.ended ? kEnded : kInk;
        y += row.line * float(row.lines.size()) + 1;
        pages.back().push_back(std::move(row));
    }
    pages_ = int(pages.size());
    page_[tab_] = std::max(0, std::min(page_[tab_], pages_ - 1));
    rows_ = pages_ ? pages[size_t(page_[tab_])] : std::vector<QuestBookRow>();

    // Rechte Seite: der gewählte Eintrag, ohne Wahl der erste des Kapitels.
    title_.clear();
    text_.clear();
    text_pages_ = 0;
    item_ = 0;
    if (entries.empty()) return;
    auto chosen = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.id == selected_[tab_]; });
    if (chosen == entries.end()) chosen = entries.begin();
    for (QuestBookRow& r : rows_)
        if (r.id && r.id == selected_[tab_]) r.color = kSelected;
    title_ = wrapped(ui, chosen->title, book_font(6, kRed), 316);
    if (tab_ == kHeroTab) {
        item_ = chosen->id;
        return;
    }
    // Absätze mit einer Leerzeile dazwischen, Seite um Seite unter dem Titel.
    std::vector<TextLine> all;
    const TextStyle st = book_font(1, kSelected);
    for (const std::string& p : chosen->paragraphs) {
        if (!all.empty()) all.emplace_back();
        for (TextLine& l : ui.painter().wrap(p, st, k, 300 * k)) all.push_back(std::move(l));
    }
    const float top = kListTop + 28.0f * float(title_.size()) - 20;
    const size_t fit = size_t(std::max(1.0f, (kTextBottom - top) / kStep));
    std::vector<std::vector<TextLine>> sheets;
    for (TextLine& l : all) {
        if (sheets.empty() || sheets.back().size() >= fit) sheets.emplace_back();
        if (sheets.back().empty() && l.words.empty()) continue;
        sheets.back().push_back(std::move(l));
    }
    text_pages_ = int(sheets.size());
    text_page_ = std::max(0, std::min(text_page_, text_pages_ - 1));
    if (text_pages_) text_ = std::move(sheets[size_t(text_page_)]);
}

std::vector<std::string> QuestBookWindow::text() const {
    std::vector<std::string> out(text_.size());
    std::transform(text_.begin(), text_.end(), out.begin(), joined);
    return out;
}

QuestBookFrame QuestBookWindow::before_hud(Ui& ui, HudInput& in, Hud& hud, const interact::Interaction& interaction,
                                           game::HeroCharacter& hero) {
    QuestBookFrame out;
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    const UiScale& us = ui.scale();
    auto bar = [&](BarButton b) {
        return in.left_pressed && mouse_x_ >= 0 && panel_contains(us, Panel::Bar, bar_button(b), mouse_x_, mouse_y_);
    };
    const bool button = bar(BarButton::Book);
    // Inventar und Buch schließen sich gegenseitig (0x6AEAC0).
    if (open_ && (hud.any_window_open() || in.key_inventory || in.key_character || bar(BarButton::Inventory))) {
        close(out);
    } else if (in.key_book || button) {
        if (open_) {
            close(out);
        } else {
            open_ = true;
            hud.set_inventory_open(false, &hero);
            hud.set_character_open(false);
            out.sounds.push_back(kSoundBookClose);
            out.sounds.push_back(kSoundBookTurn);
        }
    }
    if (button) {
        in.left_pressed = false;
        out.over_ui = out.click_used = true;
    }
    if (!open_) return out;
    if (in.key_escape) {
        close(out);
        in.key_escape = false;
        out.escape_used = true;
        return out;
    }
    layout(ui, interaction, hero);

    bool inside = hot(us, kWindow);
    int mark = -1;
    for (int c = 0; c < kChapters; ++c)
        if ((chapters_ & (1u << c)) && hot(us, mark_rect(c))) mark = c;
    inside = inside || mark >= 0;
    if (!inside) return out;
    out.over_ui = true;
    if (in.left_pressed) {
        out.click_used = true;
        if (hot(us, kClose)) {
            close(out);
        } else if (mark >= 0) {
            if (tab_ != kHeroTab && mark != chapter_[tab_]) {
                chapter_[tab_] = mark;
                page_[tab_] = text_page_ = 0;
                selected_[tab_] = 0;
            }
            out.sounds.push_back(kSoundBookTurn);
        } else if (hot(us, kListPrev) && page_[tab_] > 0) {
            --page_[tab_];
        } else if (hot(us, kListNext) && page_[tab_] + 1 < pages_) {
            ++page_[tab_];
        } else if (hot(us, kTextPrev) && text_page_ > 0) {
            --text_page_;
        } else if (hot(us, kTextNext) && text_page_ + 1 < text_pages_) {
            ++text_page_;
        } else {
            for (int t = 0; t < kTabs; ++t)
                if (hot(us, tab_rect(t, t == tab_))) {
                    tab_ = t;
                    text_page_ = 0;
                    out.sounds.push_back(kSoundBookTurn);
                    out.sounds.push_back(kSoundBookTurn);
                }
            // Eine Zeile wird in ihrer ersten Textzeile getroffen, rechts vom Zeichen (0x6B3640).
            for (const QuestBookRow& r : rows_)
                if (r.id && hot(us, RectF{176, r.y, 160 + kListWidth - 176, r.line})) {
                    selected_[tab_] = r.id;
                    text_page_ = 0;
                }
        }
        layout(ui, interaction, hero);
    }
    in.left_pressed = in.right_pressed = false;
    return out;
}

void QuestBookWindow::arrow(Ui& ui, int lit, int dark, const RectF& r) const {
    draw_piece(ui, *images_, hot(ui.scale(), r) ? lit : dark, r, kA);
}

void QuestBookWindow::draw(Ui& ui, const game::HeroCharacter& hero) {
    if (!open_ || !ui.renderer() || !images_) return;
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const UiScale& us = ui.scale();
    ui.renderer()->set_filter(TextureFilter::Linear);
    auto whole = [&](const char* name, float x, float y, float w, float h) {
        const float px[4] = {x, x + w, x + w, x}, py[4] = {y, y, y + h, y + h};
        draw_texture_quad(ui, img.atlas(name), px, py, kA);
    };
    // Reihenfolge wie 0x6AEEC0: Buch, Reiter, Lesezeichen, Pergament, Schließen, Seiten.
    for (int i = 0; i < 6; ++i) {
        const int column = i % 3, row = i / 3;
        char name[32];
        std::snprintf(name, sizeof(name), "GUI_BOOK_BASE%d.TGA", i + 1);
        whole(name, 128.0f + 256.0f * float(column), 128.0f + 256.0f * float(row), 256, 256);
    }
    const int tab_images[kTabs] = {kQuestTabImage, hero_tab_image(hero.hero_class()), kInfoTabImage};
    for (int t = 0; t < kTabs; ++t) {
        const RectF r = tab_rect(t, t == tab_);
        draw_piece(ui, img, tab_images[t], RectF{r.x, r.y, 64, 102}, kA);
    }
    for (int c = 0; c < kChapters; ++c) {
        if (!(chapters_ & (1u << c))) continue;
        const bool selected = tab_ == kHeroTab || c == chapter_[tab_];
        const int* pair = tab_ == kHeroTab ? kItemMark : tab_ == kBookTab ? kBookMarks[c] : kMarks[c];
        draw_piece(ui, img, pair[selected || hot(us, mark_rect(c)) ? 1 : 0], mark_rect(c), kA);
    }
    // Pergament: je Seite vier Stücke eines Satzes. Das Original würfelt den Satz, hier links 1, rechts 2.
    for (int side = 0; side < 2; ++side) {
        const float x = side == 0 ? 128.0f : 512.0f;
        const int set = 1447 + 4 * side;
        draw_piece(ui, img, set, RectF{x, 128, 256, 256}, kA);
        draw_piece(ui, img, set + 1, RectF{x, 384, 256, 256}, kA);
        draw_piece(ui, img, set + 2, RectF{x + 256, 128, 128, 256}, kA);
        draw_piece(ui, img, set + 3, RectF{x + 256, 384, 128, 256}, kA);
    }
    draw_piece(ui, img, 359, kClose, kA);

    auto line = [&](const std::string& s, const TextStyle& st, float x, float top, TextAlign al) {
        const float ascent = float(ui.painter().font(st, us.scale).ascent()) / us.scale;
        ui.text(s, st, x, top + ascent, al, 1.0f, kA);
    };
    uint32_t chapter_text = chapter_[0] < 5 ? uint32_t(9000 + chapter_[0]) : 0;
    if (tab_ == kHeroTab) chapter_text = 9033;
    if (tab_ == kBookTab) chapter_text = chapters_ ? kBookChapterText[chapter_[kBookTab]] : 0;
    if (chapter_text) line(res_text(gd, chapter_text), book_font(6, kRed), 302, 160, TextAlign::Center);
    for (const QuestBookRow& r : rows_) {
        if (!r.id) {
            draw_piece(ui, img, 238, RectF{r.x, r.y, 0, 0}, kA);
            draw_piece(ui, img, 239, RectF{r.x + 151, r.y, 0, 0}, kA);
            continue;
        }
        if (r.icon) draw_piece(ui, img, r.icon, RectF{160, r.y + 2, 16, 16}, kA);
        const bool over = hot(us, RectF{160, r.y, kListWidth, r.line});
        const TextStyle st = book_font(r.main ? 5 : 1, over ? kHover : r.color);
        for (size_t i = 0; i < r.lines.size(); ++i) line(r.lines[i], st, r.x, r.y + r.line * float(i), TextAlign::Left);
    }
    const TextStyle red = book_font(6, kRed), count = book_font(6, kSelected);
    for (size_t i = 0; i < title_.size(); ++i) line(title_[i], red, 698, 160 + 28.0f * float(i), TextAlign::Center);
    const float top = kListTop + 28.0f * float(title_.size()) - 20;
    if (!text_.empty()) {
        const TextStyle st = book_font(1, kSelected);
        const RectF p = us.place(RectF{548, top, 0, 0}, kA);
        const float ascent = float(ui.painter().font(st, us.scale).ascent());
        ui.painter().draw_lines(ui.renderer(), text_, st, us.scale, p.x, p.y + ascent, kStep * us.scale, 300 * us.scale,
                                true);
    }
    if (item_) {
        // Gegenstand im Kreis (0x6B1FF0), ruhend; das Original lässt ihn schaukeln.
        whole("GUI_BOOK_CIRCLE.TGA", 556, 246, 290, 290);
        const WeaponRecord* w = gd.weapons.find(uint32_t(item_));
        const int cw = w && w->width ? w->width : 1, ch = w && w->height ? w->height : 1;
        const float cell = std::min(kCell * 2.5f, 220.0f / float(std::max(cw, ch)));
        int budget = 1;
        const TextureId tex =
            pictures_ ? pictures_->get(*ui.renderer(), uint32_t(item_), cw, ch, cell * us.scale, &budget) : 0;
        if (tex) {
            int tw = 0, th = 0;
            ui.renderer()->texture_size(tex, tw, th);
            const RectF r{701 - cell * float(cw) * 0.5f, 391 - cell * float(ch) * 0.5f, cell * float(cw),
                          cell * float(ch)};
            ui.renderer()->draw_sprite(tex, RectI{0, 0, tw, th}, us.place(r, kA), 0xffffffffu, BlendMode::Alpha);
        }
    }
    auto pages = [&](int page, int of, float x) {
        if (of) line(std::to_string(page + 1) + "/" + std::to_string(of), count, x, 576, TextAlign::Center);
    };
    pages(page_[tab_], pages_, 302);
    pages(text_page_, text_pages_, 698);
    if (page_[tab_] > 0) arrow(ui, 1170, 1171, kListPrev);
    if (page_[tab_] + 1 < pages_) arrow(ui, 1172, 1173, kListNext);
    if (text_page_ > 0) arrow(ui, 1170, 1171, kTextPrev);
    if (text_page_ + 1 < text_pages_) arrow(ui, 1172, 1173, kTextNext);
}

bool QuestBookWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) const {
    RectF r{};
    int n = 0;
    if (name == "book:close") {
        r = kClose;
    } else if (name == "book:next") {
        r = kListNext;
    } else if (name == "book:textnext") {
        r = kTextNext;
    } else if (std::sscanf(name.c_str(), "book:tab:%d", &n) == 1 && n >= 0 && n < kTabs) {
        r = tab_rect(n, n == tab_);
    } else if (std::sscanf(name.c_str(), "book:chapter:%d", &n) == 1 && n >= 0 && n < kChapters) {
        r = mark_rect(n);
        r.w = 40;  // der Teil neben dem Pergament
    } else if (std::sscanf(name.c_str(), "book:row:%d", &n) == 1) {
        for (const QuestBookRow& row : rows_)
            if (row.id && n-- == 0) r = RectF{176, row.y, 160 + kListWidth - 176, row.line};
        if (r.w <= 0) return false;
    } else {
        return false;
    }
    panel_center(us, Panel::Book, r, sx, sy);
    return true;
}

}  // namespace sacred::hud
