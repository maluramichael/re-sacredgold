#pragma once
// Kreaturen, Objekte und Held einer Spielsitzung als bewegliche Objekte der Welt (Paket flow): je Bild die im
// Bild liegenden Kreaturen und Skriptobjekte geladener Sektoren als SceneObject in Liste 3 ihrer Zelle, mit
// Modell aus ActorModels, Bewegung nach der Gangart, Standhöhe und Richtung wie der Held (docs/module-game.md).
// Verdeckung: Statics späterer Zeilen zeichnen über die Modelle wie beim Helden; die Modelle untereinander
// verdecken sich über den Z-Puffer (SceneModel::world_depth).
//
// Objekte (OpenSacred docs/02 §7.3 "CreateObj", dort am Code und im laufenden Original belegt): das Modell
// steht dort, wo der Weltpunkt (20) auf Höhe 0 erscheint, auf der Standhöhe seiner Zelle auf seiner Ebene, und
// liegt in der Zeichenliste seiner Zelle (04). Ohne Weltpunkt in der Zellmitte. Ausrichtung über die Richtung
// in Grad (0x44DDC0). Türen stehen in ihrer Ruhelage (geschlossen), Effekte (Kategorie 12) haben kein Modell.
#include <cstdint>
#include <memory>
#include <vector>

#include "game/session.h"
#include "scene/actor_models.h"
#include "scene/scene_outfit.h"
#include "scene/world_scene.h"

namespace sacred {
class TextureLookup;
}

namespace sacred::scene {

struct ActorSceneStats {
    int creatures = 0, objects = 0;  // gezeichnet
    int missing_models = 0;          // ohne Modell (fehlend oder noch nicht geladen)
    int culled = 0;                  // außerhalb des Bildes oder in ungeladenen Sektoren
};

// Erweiterung Paket interact: Bildschirmrahmen eines gezeichneten Modells (Treffertest für den Mauszeiger), aus
// dem letzten Zeichnen (SceneModel::last_x0 ... last_y1), Bildschirmpixel.
struct ActorHit {
    enum Kind : uint8_t { Hero = 0, Creature = 1, Object = 2 } kind = Hero;
    uint32_t id = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float head_x = 0, head_y = 0;   // Kopfknochen auf dem Bildschirm, ohne ihn die Mitte der Oberkante
    double foot_x = 0, foot_y = 0;  // Fußpunkt in Weltpixeln (Höhe 0)
};

class ActorScene {
public:
    ActorScene(game::GameSession& session, ActorModels& models, TextureLookup& lookup, TexturePages& pages);

    // Fügt die sichtbaren Kreaturen und Objekte als SceneObject an out an. now: Zeit für den Zwischenspeicher.
    void collect(const game::View& v, double now, std::vector<SceneObject>& out);
    // Lädt die Modelle aller Kreaturen und Objekte im Umkreis (Zellen) einer Zelle sofort (Ladebildschirm).
    int preload_around(int cx, int cy, int radius, double now);
    const ActorSceneStats& stats() const { return stats_; }
    bool draw_objects = true, draw_creatures = true;
    // Rahmen der Modelle des zuletzt gezeichneten Bildes in Zeichenreihenfolge (Paket interact).
    const std::vector<ActorHit>& hits() const { return *hits_; }
    // Zubehör des Helden, wie es das letzte collect oder preload_around aus dem Inventar gebaut hat.
    const std::vector<OutfitPiece>& hero_pieces() const { return hero_pieces_; }
    // Waffen und Schild in den Händen einer Kreatur, wie collect sie zeichnet.
    std::vector<OutfitPiece> weapons_of(const game::Creature& c) const;

private:
    // Baut das Zubehör neu, wenn sich die Belegung der Plätze geändert hat.
    void update_hero_outfit();

    OutfitSlots hero_slots_{};
    std::vector<OutfitPiece> hero_pieces_;
    bool hero_dressed_ = false;

    game::GameSession& s_;
    ActorModels& models_;
    TextureLookup& lookup_;
    TexturePages& pages_;
    ActorSceneStats stats_;
    std::shared_ptr<std::vector<ActorHit>> hits_ = std::make_shared<std::vector<ActorHit>>();
};

}  // namespace sacred::scene
