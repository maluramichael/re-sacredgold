#pragma once
// Zubehör eines Trägers in der Welt: welche Teile der Held nach seinem Inventar zeigt und wie sie nach ihm
// gezeichnet werden. Die Regeln (Plätze, Knochen, Standardteile) stehen in model/outfit.h; hier nur die Modelle
// aus ActorModels. Der Träger wird mit allen seinen Netzen gezeichnet, darunter jedes Teil in seiner Pose am
// selben Fußpunkt (OpenSacred docs/re/equipment.md "Worn items and the classes' defaults").
#include <vector>

#include "game/hero_character.h"
#include "model/outfit.h"
#include "scene/actor_models.h"

namespace sacred::scene {

// Ein Teil mit geladenem Modell, gültig für das laufende Bild.
struct ScenePiece {
    ActorModel* am = nullptr;
    Mounting mount;
    int texture = -1;      // ersetzt die Texturen des Modells, -1: die des Modells
    ItemEffect effect;     // Zusatzschichten unter der Textur
    bool shimmer = false;  // OutfitPiece::shimmer
};

// Belegung der 19 Plätze mit Item-Typen.
OutfitSlots worn_slots(const game::HeroInventory& inventory);

// Plätze einer Kreatur nach ihrem equipment: die Hände wie im Kampf (0x54ACC0), jedes weitere Teil in den ersten
// freien Platz seiner Kategorie (0x54B130).
OutfitSlots creature_slots(const ItemTable& items, const WeaponTable& weapons, const std::vector<int32_t>& equipment);

// Modelle zu den Teilen, sofort geladen (ein Wechsel im Inventar soll im nächsten Bild zu sehen sein). Teile ohne
// Modell in models.pak fehlen im Ergebnis.
std::vector<ScenePiece> load_pieces(ActorModels& models, const std::vector<OutfitPiece>& pieces, double now);

// Zeichnet die Teile eines Trägers, dessen Pose schon steht (nach SceneModel::pose). seconds: Bildzeit der
// bewegten Zusatzschichten. shadows: jedes Teil wirft vor seinem Modell den Schatten seiner Gestalt wie sein
// Träger (0x44B230 bei 0x44B82D, nur auf dem Boden).
void draw_pieces(Renderer& r, const SceneModel& host, const std::vector<ScenePiece>& pieces, const game::View& v,
                 double foot_wx, double foot_wy, double height_units, double dir_a, double dir_b, TextureLookup& lookup,
                 TexturePages& pages, double seconds, bool shadows = false);

}  // namespace sacred::scene
