#pragma once
// Bausteine der Oberfläche im Sofortmodus (ui.h): Knopf mit Zuständen, Text, Haken, Regler, Klappliste,
// Rahmen, Titelleiste, Trennleiste, Eingabefeld. Rechtecke in virtuellen Pixeln (1024x768, Anker Mitte).
// Jeder Baustein bekommt eine Kennung (id != 0), über die der Druck zwischen Bildern verfolgt wird.
//
// Aussehen nach dem Original (Stücke der Bildtabelle, ui.h), Lage und Farben nach OpenSacred
// docs/re/menus.md ("The choice of the hero", "The options window", "The buttons' words"), dort am Code der
// GOG-Exe belegt und an Bildern gemessen; hier übernommen, also vermutet, soweit nicht in docs/module-ui.md
// anders vermerkt.
#include <string>
#include <vector>

#include "ui/ui.h"

namespace sacred {

enum class WidgetState : uint8_t { Normal, Hover, Pressed, Disabled };

struct WidgetResult {
    WidgetState state = WidgetState::Normal;
    bool clicked = false;  // Taste über dem Baustein losgelassen, nachdem der Druck dort begann
};

// Logik eines Knopfs ohne Zeichnen: Maus darüber, gedrückt (Druck begann hier und Taste gehalten),
// Klick beim Loslassen über dem Knopf.
WidgetResult button_behavior(Ui& ui, int id, const RectF& v, bool enabled);

// Schrift 1 des Originals (AntiquaSSK 13, 17 Pixel Geviert) in Weiß.
TextStyle style_font1();
// Schrift 3 (AntiquaSSK 16, 21 Pixel).
TextStyle style_font3();
// Schrift 7 (AntiquaSSK 8, 11 Pixel).
TextStyle style_font7();

// Knopf des Originals (cUI_Button2): Stück 281 über das Rechteck gestreckt, 280 links (45 breit) und 282
// rechts (46 breit) außerhalb; Wort in Schrift 1 mittig, Füße auf y + h/2 + 8 + dy (dy = -4 bei Heldenwahl
// und Spielständen, -3 im Optionsfenster); weiß, unter der Maus (255, 255, 128), gesperrt (127, 127, 127).
// Gedrückt (eigene Festlegung, das Original hat kein eigenes Bild): Wort einen Pixel tiefer, Knopf dunkler.
WidgetResult button(Ui& ui, int id, const RectF& v, const std::string& label, bool enabled = true, float dy = -4);
// Nur zeichnen (für Tests und Bildschirme, die den Zustand selbst bestimmen).
void draw_button(Ui& ui, const RectF& v, const std::string& label, WidgetState state, float dy = -4);

// Rahmen der Art 1 (Tafel der Heldenwahl, Optionsfenster, Abfrage): Stücke 310 bis 321 außen um das Kästchen,
// Breite und Höhe Vielfache von 32.
void draw_frame(Ui& ui, const RectF& box);
// Titelleiste der Art 2: Stück 342 links, 343 wiederholt, 344 rechts, je 32 x 32; Text in Schrift 7 mittig.
void draw_title_bar(Ui& ui, float x, float y, float w, const std::string& title);
// Trennleiste: 296 links, 294 wiederholt, 297 rechts zuletzt über das letzte Mittelstück, 17 hoch.
void draw_separator(Ui& ui, float x, float y, float w);
// Eingabefeld (nur Anzeige): 331 Wappen links (31 breit), 333 gestreckt, 334 rechts; Text in Schrift 1, jedes
// Zeichen wörtlich. Passt der Text nicht, steht sein Ende da (Original: Namensfeld der Heldenwahl). editable false:
// Feld nur zum Lesen mit 332 statt des Wappens (Charakterliste, Spielstände).
void draw_field(Ui& ui, const RectF& v, const std::string& text, bool caret, bool editable = true);
// Der Teil am Ende von text, der in ein Feld der Breite width passt.
std::string field_tail(Ui& ui, const std::string& text, const TextStyle& st, float width);

// Haken (cUI_Button2 mit Bild 323 an, 272 aus, 35 x 36). Klick schaltet um. Unter der Maus ein weicher
// Schein (vereinfacht aus dem Original, das den Baustein 49-mal versetzt additiv zeichnet).
WidgetResult tick(Ui& ui, int id, float x, float y, bool* value);
// Leuchten unter der Maus (cUI_Button2 mit Flag 0x8000000, Exe 0x732220): 49 Kopien des Stücks, additiv.
void draw_glow(Ui& ui, int piece, float x, float y);
// Auswahlknopf einer Gruppe (Bild 323 gesetzt, 272 leer, 35 x 36): ein Druck wählt ihn (kein Umschalten zurück).
// Gibt true zurück, wenn *selected von einem anderen Wert auf index gesprungen ist.
bool radio(Ui& ui, int id, float x, float y, int index, int* selected);

// Regler (cUI_Scrollbar, waagerecht): 263 "-" links (37 x 37), 265 "+" rechts (40 x 37), 264 Schiene
// dazwischen, 262 Knauf (30 x 37). Innere Bahn ab x + 52, Breite w - 107. positions Stufen, value 0..1.
// Gibt true zurück, wenn sich der Wert geändert hat.
bool slider(Ui& ui, int id, const RectF& v, int positions, float* value);

// Klappliste (cUI_Combobox): Stück 281 über die Leiste, 324 und 325 als Knöpfe an den Enden; Wert mittig in
// Schrift 1. Ein Druck auf Leiste oder Knöpfe öffnet die Liste darunter. Die Liste zeichnet und bedient
// combo_popup, das der Bildschirm nach allen anderen Bausteinen aufruft.
WidgetResult combo(Ui& ui, int id, const RectF& bar, const std::vector<std::string>& items, int index);
// Offene Liste: Kasten (31, 31, 31) mit Alpha 175, Einträge 22 Pixel Abstand, Eintrag unter der Maus gelb;
// jeder Druck schließt die Liste, ein Druck auf eine Zeile wählt sie. true, wenn *index sich geändert hat.
bool combo_popup(Ui& ui, int id, const RectF& bar, const std::vector<std::string>& items, int* index);

// Leuchtende Textzeile des Hauptmenüs (Carolingia, golden, Kontur), Trefferfläche hit.
struct MenuItemLook {
    float alpha = 1;       // Einblenden
    bool lit = false;      // unter der Maus oder per Tastatur gewählt
    bool enabled = true;
};
void draw_menu_item(Ui& ui, const std::string& text, float center_x, float center_y, const MenuItemLook& look,
                    TextureId glow);
TextStyle style_menu_item();

}  // namespace sacred
