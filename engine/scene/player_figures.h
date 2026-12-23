#pragma once
// Helden der anderen Spieler im Mehrspieler (Paket net, docs/module-net.md "Integration"): je Figur das
// Granny-Modell ihrer Klasse aus ActorModels, Stehen oder Laufen, Standhöhe ihrer Zelle auf ihrer Ebene und
// Richtung wie der eigene Held (scene/actor_scene.cpp), als SceneObject in Liste 3 ihrer Zelle. Sichtbarkeit nach
// dem Gebäudezustand des eigenen Helden wie bei Kreaturen (eine Figur im Stockwerk eines Gebäudes erscheint nur,
// wenn der eigene Held die Ebene sieht).
#include <string>
#include <vector>

#include "game/session.h"
#include "model/outfit.h"
#include "scene/actor_models.h"
#include "scene/world_scene.h"

namespace sacred {
class TextureLookup;
}

namespace sacred::scene {

struct RemoteFigure {
    std::string model;    // Modellname der Klasse (HeroSetup::model)
    int texture = -1;     // Items.pak +0x08 der Klasse als Rückfall, -1 keiner
    double x = 0, y = 0;  // Welteinheiten
    int floor = 0;
    double dir_x = 1, dir_y = 1;
    bool running = false;
    double clip_time = 0;  // Zeit in der Bewegung (schon mit dem Takt der Klasse)
    int weapon_class = 0;  // of the motions (motion_weapon_class)
    std::vector<OutfitPiece> pieces;
    int art_slot = 0;     // motion of an art instead of standing and running, 0 none
    double art_part = 0;  // how far into it, 0 to 1
};

struct PlayerFigureStats {
    int drawn = 0, culled = 0, missing = 0;
};

class PlayerFigures {
public:
    PlayerFigures(game::GameSession& session, ActorModels& models, TextureLookup& lookup, TexturePages& pages);
    void collect(const game::View& v, double now, const std::vector<RemoteFigure>& figures,
                 std::vector<SceneObject>& out);
    // Bildpunkt über dem Kopf der Figur (für Namen und Chat); false, wenn sie nicht gezeigt wird.
    bool head_point(const game::View& v, const RemoteFigure& f, double* sx, double* sy);
    const PlayerFigureStats& stats() const { return stats_; }

private:
    bool visible(const RemoteFigure& f);
    game::GameSession& s_;
    ActorModels& models_;
    TextureLookup& lookup_;
    TexturePages& pages_;
    PlayerFigureStats stats_;
};

// Bildpunkt über dem Kopf eines Helden an (x, y) auf seiner Standhöhe (für den eigenen Helden und die anderen).
void hero_head_point(game::GameSession& s, const game::View& v, double x, double y, int floor, double* sx, double* sy);

}  // namespace sacred::scene
