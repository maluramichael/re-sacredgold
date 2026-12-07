#pragma once
// Wegpunkte (Teleportersteine). Beleg an der GOG-Exe 2.28, ausführlich in docs/module-interact.md "Wegpunkte":
//   - Der Befehl Teleporter (130, 0x4AE040) setzt je Zahl 0B das Bit der Kennung am Helden, hält ihn an und öffnet
//     selbst das Auswahlfenster: Liste der Hauptwelt, bei einer letzten Kennung über 13 die der Unterwelt. Die
//     Skripte rufen ihn aus den Auslöseflächen der Tore (OMO-1Wegpunkte_*), also beim Betreten des Tors.
//   - Das Fenster ist eine Textliste (Zeichnen 0x721ECE, Klick 0x7218DD): Titel UI_PORTAL_TITLE, je Ziel eine Zeile,
//     nicht freigeschaltete grau und ohne Wirkung. Ein Klick schickt das Ereignis 0x16 mit der Kennung.
//   - Das Ereignis (EE_USEPORTAL, 0x6195D1, Sprungtabelle 0x619B0C) setzt den Helden auf die Zelle der Kennung am
//     Boden. Der Heimatpunkt bleibt.
#include <cstdint>
#include <vector>

namespace sacred::interact {

struct Portal {
    int id;             // Zahl des Befehls Teleporter und Bit im Wort des Helden
    int cx, cy;         // Ankunftszelle (Boden), nicht immer die Zelle des Tors
    const char* label;  // Textschlüssel der Zeile
};

// Ziel mit dieser Kennung; nullptr für unbenutzte. Die Kennungen 13 und 27 (Insel) zeigt das Original nur im
// Netzwerkspiel; die Engine lässt sie weg.
const Portal* portal(int id);
// Zeilen eines Fensters in der Reihenfolge des Originals: Hauptwelt 0 bis 12, Unterwelt 14 bis 20.
std::vector<const Portal*> portal_list(bool underworld);
// Tore, die die Skripte mit CreateObj setzen (FX_STARGATE und FX_STARGATE_UW).
inline bool is_gate_type(int32_t type) {
    return type == 802 || type == 1180;
}

// Das offene Auswahlfenster. Flüchtig, steht nicht im Spielstand.
struct PortalMenu {
    bool open = false;
    bool underworld = false;
    int cx = 0, cy = 0;  // Zelle des Helden beim Öffnen; verlässt er sie, geht das Fenster zu
};

}  // namespace sacred::interact
