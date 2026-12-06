#pragma once
// Ruhelage eines liegenden Gegenstands: die Winkel, in denen sein Modell zu liegen kommt. Das Original zeichnet
// einen Gegenstand am Boden als 3D-Modell seines Typs mit der Textur aus Items.pak +0x08; Waffen und Münzen sind so
// modelliert, dass sie in der Ruhelage des Modells flach liegen (am Modell gemessen: Länge in x/y, Höhe in z unter
// 2 Einheiten).
//
// Herkunft (OpenSacred docs/re/items.md "On the ground", dort am Code und am laufenden Original gelesen):
//   - Die Beute eines Todes wird geworfen (0x44DED0): Geschwindigkeit 190 nach oben, Drehung um jede Achse mit
//     R(-6, 6); der Schritt je Bild (0x44DFE0) zieht 290,81 je Sekunde ab. Der Flug beginnt auf der Welthöhe 0 und
//     endet auf dem Boden; was er dabei gedreht hat, bleibt: das Teil liegt also nicht unbedingt flach. Liegt der
//     Boden höher als der erste Schritt (rund 3 Einheiten bei 60 Bildern je Sekunde), liegt der Gegenstand sofort,
//     fast ungedreht.
//   - Goldhaufen (5120 bis 5135) und Runen (5375 bis 5631) bleiben aufrecht, also ungedreht.
//   - Der Wurf eines Behälters zu seinem Öffner ist ein Bogen (containers.md "The throw"); eine Drehung nennt die
//     Quelle dafür nicht: ungedreht (vermutet).
// Von 3.688 Beutetypen sind 34 in Tragehöhe modelliert (Netz mehr als 10 Einheiten über dem Ursprung, meist
// Magierstäbe). Was das Original mit ihnen tut, ist nicht gelesen; scene::ActorScene setzt ein schwebendes Teil auf
// den Boden (vermutet).
// Vermutet: Winkel in Bogenmaß je Sekunde und die Reihenfolge der Achsen (math3d.h rotation_xyz).
// Nicht nachgebaut: der Flug selbst, der Gegenstand liegt sofort.
#include <cstdint>

#include "model/math3d.h"
#include "rules/random.h"

namespace sacred::interact {

bool lies_upright(uint32_t type);
// Dauer des Wurfs auf Boden dieser Höhe (Welteinheiten), mindestens ein Schritt.
double throw_seconds(double ground_height);
// Winkel (Bogenmaß um x, y, z) eines geworfenen Gegenstands, wenn er zur Ruhe kommt.
Vec3 thrown_rest_angles(uint32_t type, double ground_height, rules::Random& r);

}  // namespace sacred::interact
