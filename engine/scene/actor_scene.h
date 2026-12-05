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
#include <vector>

#include "game/session.h"
#include "scene/actor_models.h"
#include "scene/world_scene.h"

namespace sacred {
class TextureLookup;
}

namespace sacred::scene {

struct ActorSceneStats {
    int creatures = 0, objects = 0;     // gezeichnet
    int missing_models = 0;             // ohne Modell (fehlend oder noch nicht geladen)
    int culled = 0;                     // außerhalb des Bildes oder in ungeladenen Sektoren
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

private:
    game::GameSession& s_;
    ActorModels& models_;
    TextureLookup& lookup_;
    TexturePages& pages_;
    ActorSceneStats stats_;
};

}  // namespace sacred::scene
