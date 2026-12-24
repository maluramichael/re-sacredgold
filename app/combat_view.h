#pragma once
// Kampf in sacred.exe (Paket combat, docs/module-combat.md): Linksklick auf eine angreifbare Kreatur, Töne der
// Kampfereignisse über die Tonprofile, Schadenszahlen über den Köpfen. Die Logik liegt in engine/game/combat;
// hier nur Eingabe, Ton und Zeichnen.
#include <cstdint>
#include <map>
#include <vector>

#include "game/combat.h"
#include "scene/actor_scene.h"

namespace sacred {

class SoundBank;
class Ui;

namespace flow {
class Soundtrack;
}

namespace game {
class GameSession;
struct View;
}  // namespace game

class CombatView {
public:
    // Kreatur unter dem Mauszeiger, die der Held angreifen darf: zuerst die gezeichneten Rahmen der Modelle
    // (vorderster Fußpunkt), sonst Combat::enemy_at. 0, wenn keine.
    uint32_t pick(game::GameSession& s, const std::vector<scene::ActorHit>& hits, const game::View& v, float mx,
                  float my) const;
    // Nur die gezeichneten Rahmen: für den Vorrang vor anderen Zielen. Die Exe ordnet nur, was gezeichnet ist
    // (0x626C50); der geschätzte Körper aus enemy_at darf kein Gespräch verdrängen.
    uint32_t pick_drawn(game::GameSession& s, const std::vector<scene::ActorHit>& hits, float mx, float my) const;
    // Spielt die Ereignisse des Bildes: Tonprofil und Gruppe, Platz rand() & 7 wie das Original (0x4261D0),
    // Lautstärke nach Abstand zum Helden, Seite nach der Lage im Bild. Ohne Tonbank werden sie nur verworfen.
    void play(game::GameSession& s, const std::vector<game::CombatEvent>& events, const game::View& v,
              flow::Soundtrack& out, const SoundBank* bank);
    // The sounds that last as long as an art's effect (HeroArts::loops): one voice each, quieter with the distance.
    void loops(game::GameSession& s, flow::Soundtrack& out, const SoundBank* bank);
    // Schadenszahlen über den Köpfen (gelb: Schaden des Helden, rot: Schaden am Helden).
    void draw(Ui& ui, const game::GameSession& s, const game::View& v) const;

private:
    uint32_t rand_state_ = 1;
    uint32_t cry_ = 0;                    // the hero's cry that sounds; a new one gives way to it (0x682A86)
    std::map<uint16_t, uint32_t> loops_;  // sound id to its voice
    int rand();
};

}  // namespace sacred
