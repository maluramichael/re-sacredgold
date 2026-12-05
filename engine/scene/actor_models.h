#pragma once
// Zwischenspeicher der Granny-Modelle für Kreaturen und Objekte (Paket flow): je Modellname ein SceneModel (von
// allen Kreaturen dieses Typs geteilt) mit den Bewegungen Stehen, Gehen, Laufen. Speicherbudget für den
// 32-Bit-Prozess: über der Obergrenze werden die am längsten unbenutzten Modelle freigegeben (nie eines aus den
// letzten Sekunden); neue Modelle werden höchstens load_per_frame je Bild geladen, damit das Bild nicht ruckelt.
//
// Bewegungsplätze nach OpenSacred docs/re/motions.md "The slots of the actions" und "Where the model lacks the
// slot": Stehen 1 bis 13 je Waffenklasse (fehlt der Platz: 2, dann 1), Gehen 27 bis 39 (fehlt er: 27, 28, 29,
// dann die Läufe 40, 41, 42), Laufen 40 bis 52 (fehlt er: die Läufe, dann die Gänge). Hier ohne Waffenklasse:
// der erste belegte Platz der Reihe (vermutet, die Waffe wird noch nicht gezeichnet).
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "model/grn.h"
#include "model/mdl.h"
#include "scene/scene_model.h"

namespace sacred::scene {

struct ActorModel {
    std::unique_ptr<SceneModel> model;
    std::shared_ptr<const GrnFile> stand, walk, run;
    // Erweiterung Paket interact: MOTION_ACTIVATE (Platz 170) und MOTION_DEACTIVATE (171) für Türen und Behälter
    // (OpenSacred docs/re/containers.md "The container (cChest3D)"), nullptr wo das Modell sie nicht hat.
    std::shared_ptr<const GrnFile> activate, deactivate;
    size_t bytes = 0;
    double used = 0;   // Zeit der letzten Benutzung (Sekunden)
    bool failed = false;
    bool static_posed = false;  // in Ruhelage gestellt (Objekte ohne Bewegung): nicht jedes Bild neu
};

struct ActorModelStats {
    size_t resident = 0, bytes = 0;
    uint64_t loads = 0, evictions = 0, failures = 0, deferred = 0;
    double load_ms = 0;
};

class ActorModels {
public:
    explicit ActorModels(const ModelPak& pak, size_t budget_bytes = 160u << 20);

    // Modell nach Namen ("SOLDIER.GRN" oder "SOLDIER"). Fehlt es und ist das Ladekontingent des Bildes
    // aufgebraucht, nullptr (deferred zählt); ohne Modell in models.pak dauerhaft nullptr.
    ActorModel* get(const std::string& name, double now);
    // Lädt sofort (Ladebildschirm). false ohne Modell.
    bool preload(const std::string& name, double now);
    void begin_frame(double now);
    void set_load_per_frame(int n) { load_per_frame_ = n; }
    const ActorModelStats& stats() const { return stats_; }
    bool has(const std::string& name) const;

private:
    ActorModel* load(const std::string& key, const std::string& name, double now);
    std::shared_ptr<const GrnFile> motion(const MdlEntry& e, const int* slots, int n);
    void trim(double now);

    const ModelPak& pak_;
    size_t budget_;
    int load_per_frame_ = 2;
    int loads_this_frame_ = 0;
    std::unordered_map<std::string, ActorModel> models_;
    std::unordered_map<int, std::weak_ptr<const GrnFile>> motions_;  // Eintrag -> geteilte Bewegung
    ActorModelStats stats_;
};

}  // namespace sacred::scene
