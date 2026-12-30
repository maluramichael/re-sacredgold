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
#include <optional>
#include <string>
#include <unordered_map>

#include "game/actors.h"
#include "game/combat.h"
#include "gamedata/motions.h"
#include "model/anim.h"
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
    size_t bytes = 0;  // without the motions, which models share
    double used = 0;   // Zeit der letzten Benutzung (Sekunden)
    bool failed = false;
    bool static_posed = false;  // in Ruhelage gestellt (Objekte ohne Bewegung): nicht jedes Bild neu
    int entry = -1;             // Eintrag in models.pak (für die Kampfbewegungen)
    std::unordered_map<int, std::shared_ptr<const GrnFile>> fight;  // Platz -> Bewegung (nullptr: fehlt)
};

struct ActorModelStats {
    size_t resident = 0, bytes = 0;  // bytes: models and motions, as of the last begin_frame or load
    uint64_t loads = 0, evictions = 0, failures = 0, deferred = 0;
    double load_ms = 0;
};

// A body's motion at a time, and what one of its hands holds.
struct Posed {
    const std::string& model;
    int slot;
    double seconds;
};
struct HeldItem {
    const std::string& model;
    uint32_t item;
    int hand;
};

// The motion a fighting pose plays.
game::FightMotion fight_kind(const game::FightPose& pose);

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

    // Kampfbewegungen (docs/module-combat.md, Plätze nach OpenSacred docs/re/motions.md "The slots of the
    // actions" und fight.md): Kampfhaltung 14 + c (sonst 14), Angriff 79 + 5c (fehlt er: 89, 84, 79; Klasse 13:
    // 241, 14 wie 12; Variante k: der k-te Platz danach), Treffer 175, Tod der Platz der Variante (173, 174, 228; fehlt
    // er: 174, 173), Laufen wie oben. nullptr, wenn das Modell keinen passenden Platz hat.
    std::shared_ptr<const GrnFile> fight_motion(ActorModel& am, game::FightMotion kind, int weapon_class, int variant);
    // Stehen, Gehen oder Laufen in der Waffenklasse: Plätze 1 + c, 27 + c, 40 + c, fehlt der Platz die Reihen oben
    // (OpenSacred docs/re/motions.md "Where the model lacks the slot"; der Held des Orakels hält mit seiner Klinge
    // die Plätze 2, 28 und 41). nullptr ohne Modell.
    std::shared_ptr<const GrnFile> gait_motion(ActorModel& am, game::Gait gait, int weapon_class);
    // The Daemon in flight (0x546A2B, 0x546A44): hovering 145, moving 148, one slot later with weapon class 2. Falls
    // back to gait_motion.
    std::shared_ptr<const GrnFile> flight_motion(ActorModel& am, game::Gait gait, int weapon_class);
    // Bewegung eines Platzes (PlayAnim der Skripte), nullptr wenn das Modell ihn nicht hat.
    std::shared_ptr<const GrnFile> slot_motion(ActorModel& am, int slot);
    // Ihre Dauer in Sekunden nach Modellnamen (lädt nur die Bewegung), 0 ohne.
    double slot_duration(const std::string& model, int slot);
    // Dauer und Zeitpunkte einer Kampfbewegung für ein Modell (lädt nur die Bewegung, nicht das Modell):
    // Dauer aus der Granny-Datei, Trefferzeitpunkte, Eigenfaktor und Fußzeitpunkte aus MOTIONS.PAK (Satz =
    // Ordinalzahl, Felder der MotionDesc +0x80..+0xA4), ohne Tabelle aus der MotionDesc in models.pak (dort bei den
    // Angriffen leer). Tod mit Variante 228 ist nur gültig, wenn das Modell den Platz hat.
    game::MotionTiming fight_timing(const std::string& model, game::FightMotion kind, int weapon_class, int variant);
    // Place of a bone, seconds into the motion of a slot (reads skeleton and motion only, once). Empty if one is
    // missing.
    std::optional<Vec3> bone_at(const std::string& model, int slot, const char* bone, double seconds);
    std::optional<Mat34> bone_matrix(const std::string& model, int slot, const char* bone, double seconds);
    // The same for a bone of a weapon the body holds in the hand slot (model/outfit.h), e.g. its "weapon_fx01".
    std::optional<Vec3> held_bone_at(const Posed& body, const char* bone, const HeldItem& held);
    void set_motion_table(const MotionTable* t) { motion_table_ = t; }
    // The slot of a body in this pose, without one in this gait; -1 if the model has none.
    int body_slot(const std::string& model, const game::FightPose& pose, game::Gait gait) const;
    // Platz, den fight_motion für das Modell wählt (-1 keiner), für Tests und Log.
    int fight_slot(const MdlEntry& e, game::FightMotion kind, int weapon_class, int variant) const;

private:
    ActorModel* load(const std::string& key, const std::string& name, double now);
    std::shared_ptr<const GrnFile> motion(const MdlEntry& e, const int* slots, int n);
    void trim(double now);
    double now_ = 0;  // of the last begin_frame
    size_t model_bytes_ = 0;

    const ModelPak& pak_;
    size_t budget_;
    int load_per_frame_ = 2;
    int loads_this_frame_ = 0;
    std::unordered_map<std::string, ActorModel> models_;
    struct SharedMotion {
        std::weak_ptr<const GrnFile> file;
        size_t bytes = 0;
    };
    std::unordered_map<int, SharedMotion> motions_;  // Eintrag -> geteilte Bewegung
    // Memory of the motions somebody still holds, each once however many models share it. Forgets the others.
    size_t live_motion_bytes();
    const MotionTable* motion_table_ = nullptr;
    std::unordered_map<std::string, game::MotionTiming> timings_;
    struct SlotPose {  // skeleton of a model bound to the motion of a slot
        std::vector<GrnBone> skeleton;
        std::shared_ptr<const GrnFile> motion;
        AnimationBinding binding;
        float scale = 1;
        double used = 0;
    };
    // The entry of the cache, loaded on first use.
    const SlotPose& slot_pose(const std::string& model, int slot);
    std::unordered_map<std::string, SlotPose> slot_poses_;
    SlotPose load_slot_pose(const std::string& model, int slot);
    struct Rig {  // skeleton and bind pose of a held item
        std::vector<GrnBone> skeleton;
        std::vector<Mat34> bind;
    };
    std::unordered_map<std::string, Rig> rigs_;
    const Rig& rig_of(const std::string& item_model);
    ActorModelStats stats_;
};

// Abfrage der Kampfbewegungen für game::Combat::set_motion_lookup: Modell des Typs aus ActorTypes, Zeiten aus
// fight_timing. models und types müssen länger leben als der Kampf.
game::MotionLookup fight_motion_lookup(ActorModels& models, game::ActorTypes& types);
// The same for game::Combat::set_bone_lookup.
game::BoneLookup fight_bone_lookup(ActorModels& models, game::ActorTypes& types);

}  // namespace sacred::scene
