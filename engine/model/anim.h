#pragma once
// Animation: Kurven auswerten, Spuren an ein Modellskelett binden, Pose und Skinning-Matrizen berechnen.
//
// Interpolation nach OpenSacred docs/02 §4.2 "Interpolation" (dort community-reported, von openheilig am
// Korpus hergeleitet und gegen Posen der Original-Laufzeit geprüft):
//   Art 0 hält den Schlüssel an oder vor t, Art 1 mischt Nachbarn linear, Art 2 ist ein quadratischer
//   B-Spline, dessen Schlüssel Kontrollpunkte sind. Für die Spanne j..j+1 mit den Zeiten ta <= tb < tc <= td
//   der Schlüssel j-1, j, j+1, j+2 (Indizes an den Rand geklemmt):
//     f1 = (t - tb) / (tc - tb), f2 = (t - ta) / (tc - ta), g = f1 + f2 - f1 f2, h = f1 (t - tb) / (td - tb),
//     Gewichte der Schlüssel j-1, j, j+1: 1 - g, g - h, h.
//   Drehungen: Schlüssel j-1 und j in die Halbkugel von j+1 drehen, mischen, dann normieren.
// Pose: lokal T * R * SS, Welt = Eltern * lokal (Ruhelage belegt über die Knochenhüllen, test_model).
// Knochen ohne Spur stehen in der Ruhelage des Modells (OpenSacred docs/02 §4.5, Granny-Verhalten).
#include <string>
#include <vector>

#include "model/grn.h"

namespace sacred {

struct BoneTransform {
    Vec3 translation;
    Quat rotation;
    Mat3 scale_shear;
};

// Wert einer Kurve zur Zeit t (Sekunden, auf den Kurvenbereich geklemmt) nach out[0..stride).
// Leere Kurven schreiben nichts und geben false.
bool sample_curve(const GrnCurve& c, float t, float* out);
// Lokale Transformation einer Spur zur Zeit t. Fehlende Kurven nehmen den Wert aus fallback.
BoneTransform sample_track(const GrnTrack& track, float t, const BoneTransform& fallback);

// Welche Spur einer Animation welchen Knochen eines Modells bewegt (-1 = keine).
struct AnimationBinding {
    std::vector<int> track_for_bone;
    int bound = 0;  // Anzahl gebundener Knochen
};

// Bindet die Spuren der Bewegungsdatei an das Modellskelett: zuerst über den Namenspfad von der Wurzel
// (Knochennamen sind nicht eindeutig, OpenSacred docs/02 §4.2 "138 files repeat bone names"), sonst über
// den Namen, wenn er im Modell nur einmal vorkommt (OpenSacred docs/02 §4.5 "Animations").
AnimationBinding bind_animation(const std::vector<GrnBone>& model_skeleton, const GrnFile& motion);

// Ruhelage-Weltmatrizen eines Skeletts.
std::vector<Mat34> bind_pose_world(const std::vector<GrnBone>& skeleton, float scale = 1.0f);

// Weltmatrizen zur Zeit t. anim und binding dürfen null sein (dann Ruhelage). scale wirkt auf
// Verschiebungen wie GrannyTransformModel/GrannyTransformAnimation mit dem Eigenmaßstab (OpenSacred §4.1).
void pose_world(const std::vector<GrnBone>& skeleton, const GrnAnimation* anim, const AnimationBinding* binding,
                float time, float scale, std::vector<Mat34>& world);

// Eine Bewegung zu einer Zeit; anim und binding dürfen null sein (Ruhelage).
struct PoseSource {
    const GrnAnimation* anim = nullptr;
    const AnimationBinding* binding = nullptr;
    float time = 0;
};

// Zwei Bewegungen je Knochen lokal gemischt: to mit dem Gewicht weight (0 bis 1) über from, wie die Gewichte von
// Granny beim Wechsel der Bewegung (0x593320: die neue steigt linear über die alte).
void blend_world(const std::vector<GrnBone>& skeleton, const PoseSource& from, const PoseSource& to, float weight,
                 float scale, std::vector<Mat34>& world);

}  // namespace sacred
