#pragma once
// Zubehör an einem Träger: getragene Teile (Rüstung, Haar, Gürtel) und an Knochen gehängte (Waffen, Schilde,
// Flügel). Rechnet nur die Weltmatrizen des Zubehörs aus denen des Trägers; Skinning und Zeichnen macht
// ModelInstance::pose_from_world.
//
// Herkunft (OpenSacred docs/re/equipment.md, am Code der GOG-Exe 2.28 belegt, dort "Worn items", "The bones",
// "The choice of the hero's figures"):
//   - Getragen (Plätze 0 bis 7 und 14 bis 16, 0x401A70): das Modell des Teils samt Skelettkopie wird auf das
//     Skelett des Trägers gelegt (GrannyWearSequence, 0x44C980): jeder Knochen nimmt die Matrix des Trägerknochens
//     gleichen Namens. Der Träger zeichnet alle seine Netze trotzdem (kein Netz wird ausgeblendet).
//   - Gehängt (0x555300, 0x44C670): die Steckdose des Zubehörs (Knochen "Bone_weapon_01", "Bone_weapon_02",
//     "Bone_spine") wird auf einen Knochen des Trägers gelegt, Maske 0x3F: Lage und Drehung, nicht der Maßstab
//     (vermutet, OpenSacred: die Dunkelelfenklingen standen mit Maßstab viermal zu lang). Fehlt die Steckdose im
//     Modell, hält der Träger das Teil an seiner Wurzel (Knochen 0).
#include <string>
#include <vector>

#include "model/grn.h"
#include "model/math3d.h"

namespace sacred {

// Knochen mit diesem Namen (Groß-/Kleinschreibung egal), -1 wenn keiner.
int find_bone(const std::vector<GrnBone>& skeleton, const std::string& name);

// Matrix ohne Maßstab und Scherung: Achsen der 3x3-Matrix normiert, Verschiebung bleibt.
Mat34 strip_scale(const Mat34& m);

// Getragenes Teil: Weltmatrix je Knochen des Teils. Knochen ohne Namensgleichen im Träger nehmen die ihres Elternknochens
// (der Wurzel: die Wurzel des Trägers).
std::vector<Mat34> worn_world(const std::vector<GrnBone>& item_skeleton, const std::vector<GrnBone>& host_skeleton,
                              const std::vector<Mat34>& host_world);

// Gehängtes Teil: socket = Name der Steckdose im Teil ("" oder fehlend: Wurzel), host_bone = Knochen des Trägers.
// item_bind = Ruhelage-Weltmatrizen des Teils. Gibt die Weltmatrizen des Teils zurück; leer, wenn der Träger den
// Knochen nicht hat.
std::vector<Mat34> hung_world(const std::vector<GrnBone>& item_skeleton, const std::vector<Mat34>& item_bind,
                              const std::string& socket, const std::vector<GrnBone>& host_skeleton,
                              const std::vector<Mat34>& host_world, const std::string& host_bone);

}  // namespace sacred
