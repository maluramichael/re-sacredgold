#pragma once
// Bilder der Gegenstände für Rucksack, Ausrüstung, Waffenplatz und Zeiger (Paket hud, docs/module-hud.md).
//
// Das Original zeichnet jeden Gegenstand als sein 3D-Modell, nicht als Symbol (OpenSacred docs/re/inventory.md
// "Drawing it", 0x40E9C0, dort am Code belegt): orthografisch, mittig in seinem Rechteck aus w x h Zellen, gedreht
// nach den Inventarwerten seines Weapon.pak-Satzes (0x434270: +0x00 Maßstab, +0x04 Drehung um X, +0x08 um Y,
// Drehung um Z um -(+0x0C), Bogenmaß). Items.pak +0x04 (Miniatur) ist bei allen 1.563 Ausrüstungstypen 0 (belegt
// am Datensatz), es gibt also keine Symbole in den Daten.
//
// Hier: das Modell (Items.pak +0x37 in models.pak) mit dem Software-Rasterer von engine/model einmal je Typ und
// Pixelgröße in ein Bild gerendert und als Textur gehalten. Abweichungen (eigene Festlegung, docs/module-hud.md):
// das Modell wird in sein Rechteck eingepasst (statt Maßstab 1 und Verschiebung +0x10/+0x18), die Kamera ist eine
// sehr ferne Perspektive (fast orthografisch), die Händigkeit wird durch Spiegeln des Bilds ausgeglichen.
#include <cstdint>
#include <map>
#include <utility>

#include "core/image.h"
#include "gfx/types.h"

namespace sacred {
class ModelPak;
class Renderer;
class TextureLookup;
struct GameData;
}  // namespace sacred

namespace sacred::hud {

class ItemPictures {
public:
    ItemPictures(const ModelPak& models, TextureLookup& textures, const GameData& gd);
    ~ItemPictures();
    ItemPictures(const ItemPictures&) = delete;
    ItemPictures& operator=(const ItemPictures&) = delete;

    // Rendert den Typ in ein Bild w x h Pixel (Alpha 0 um das Modell). false, wenn es kein Modell gibt.
    bool render(uint32_t type, int width, int height, Image& out) const;

    // Textur des Typs für ein Rechteck aus w x h Zellen bei cell_px Pixeln je Zelle (gerundet, höchstens 96);
    // beim ersten Mal gerendert. budget zählt neue Bilder je Bild herunter (nichts Neues, wenn 0). 0, wenn es
    // kein Modell gibt oder das Budget erschöpft ist.
    TextureId get(Renderer& r, uint32_t type, int cells_w, int cells_h, float cell_px, int* budget);
    void clear(Renderer& r);
    size_t cached() const { return cache_.size(); }

private:
    const ModelPak& models_;
    TextureLookup& textures_;
    const GameData& gd_;
    std::map<std::pair<uint32_t, int>, TextureId> cache_;  // (Typ, Pixel je Zelle) -> Textur, 0 kein Modell
};

}  // namespace sacred::hud
