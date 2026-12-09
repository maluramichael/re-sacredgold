#pragma once
// Pferde des Helden (docs/module-horses.md): Pferdehändler und Ställe aus den Skripten, Kaufen, Verkaufen und Heilen,
// Aufsitzen und Absteigen, Tempo im Sattel, Zuschläge des Reiters. Ohne Fenster und Renderer; Fenster und Klicks
// stehen in interact/horse.cpp und hud/horse_window.cpp, die Darstellung in scene/riding.cpp.
//
// Ein Pferd ist eine Kreatur der Creature.pak-Klasse 4 (0x4266F0) in der Population. Was nur Pferde haben, hält diese
// Tabelle nach der Kennung der Kreatur: Pferdeklasse (+0x400), Gesprächsmarke (+0x245), Eigentum (+0x570), Händler.
// Beritten folgt das Pferd dem Helden, der Held steuert (eigene Festlegung, docs/abweichungen.md): das Original
// steuert das Pferd und setzt den Reiter in sein Bein (0x4F4770).
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/actors.h"
#include "game/coords.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "rules/horses.h"

namespace sacred::script {
struct Record;
}

namespace sacred::game {

class GameSession;

// Gesprächsmarken (+0x245): ab 100.000 öffnet ein Gespräch das Pferdefenster statt eines Dialogs (0x52BA16).
constexpr int kHorseTalkStamp = 100000;
constexpr uint32_t kHorseSaveTag = save_tag('H', 'O', 'R', 'S');  // Abschnitt der Pferde im Spielstand
constexpr int kStampStable = 160000;                              // Pferd im Stall (0x63 von SetNPCState)
constexpr int kStampStableGuard = 170000;  // dasselbe beim Händler im Wächtermodus (+0x1F4 Bit 0x4000)
constexpr int kStampTrader = 180000;       // der Pferdehändler selbst (Marke 64)

struct HorseInfo {
    int cls = 0;          // Byte +0x400, 0 heißt Klasse 1
    int stamp = 0;        // +0x245
    bool owned = false;   // gehört dem Helden (Verknüpfung +0x570 in beide Richtungen)
    uint32_t trader = 0;  // Händler, dem es gehört, 0 keiner
};

// Der Platz eines Pferdes im Stall des Händlers: wo es steht und was nach einem Kauf nachgestellt wird.
struct Stall {
    uint32_t trader = 0;
    int32_t type = 0;
    int cls = 0;
    int level = 1;
    std::vector<int32_t> gear;
    double x = 0, y = 0;
    int floor = 0;
    uint32_t horse = 0;  // das Pferd dort
};

// Zustände des Pferdefensters (0x6BE6E0), Werte wie im Original.
enum class HorseDeal : uint8_t {
    None = 0,
    TraderSell = 1,  // auf dem Händler: das eigene Pferd verkaufen oder heilen
    HorseBuy = 2,    // auf einem Pferd ohne Besitzer: kaufen
    NoHorse = 3,     // auf dem Händler, der Held hat kein Pferd
    TooFar = 4,      // auf dem Händler, das Pferd liegt jenseits von 1.000
    CannotRide = 5,  // auf einem Pferd, das der Held nicht reiten darf
    Dwarf = 16       // der Held ist der Zwerg
};

struct HorseQuote {
    uint32_t base = 0, asking = 0, sale = 0, heal = 0;
    int cls = 1, level = 1, riding_needed = 0, riding_skill = 0;
    int pace = 0;
    int health = 0, max_health = 0;
};

enum class MountResult : uint8_t { Ok, NoHorse, Dead, Far, NotFree, ForSale, Skill, Dwarf, Riding, Busy };

class Horses {
public:
    explicit Horses(GameSession& s);

    // ---- Skripte: CreateNPC und SetNPCState melden ihre Marken (0x90 Klasse, 1F Stufe, 63 Händler oder "hero") ----
    void note_state(Creature& c, const script::Record& r);

    // ---- Abfragen ----
    bool is_horse(const Creature& c) const;
    bool is_trader(const Creature& c) const { return (c.services & kServiceHorseTrader) != 0 && !c.hostile && !c.dead; }
    const HorseInfo* info(uint32_t id) const;
    HorseInfo& ensure(uint32_t id) { return info_[id]; }
    int class_of(const Creature& c) const;
    int level_of(const Creature& c) const;
    // Im Stall zu kaufen: Marke 100.000 oder mehr und kein Eigentum.
    bool for_sale(const Creature& c) const;
    uint32_t own() const { return own_; }
    uint32_t mount() const { return mount_; }
    bool riding() const { return mount_ != 0; }
    // Das Pferd unter dem Helden, nullptr zu Fuß.
    const Creature* mounted() const { return creature(mount_); }
    const std::vector<Stall>& stalls() const { return stalls_; }
    const std::map<uint32_t, HorseInfo>& infos() const { return info_; }

    // ---- Preise (rules/horses.h) ----
    HorseQuote quote(const Creature& horse) const;
    int hero_skill(int skill) const;

    // ---- Fenster ----
    // Zustand auf diesem Händler (trader) oder diesem Pferd (horse): genau eines von beiden ist gesetzt.
    HorseDeal deal_state(const Creature* trader, const Creature* horse) const;

    // ---- Handeln ----
    bool buy(uint32_t horse);
    // Das eigene Pferd an den Händler: ein lebendes gehört ihm, der Held bekommt 0,66 des verlangten Preises; ein totes
    // geht unbezahlt (0x6BE507).
    bool sell(uint32_t trader);
    bool heal(uint32_t trader);

    // ---- Reiten ----
    MountResult can_mount(uint32_t horse) const;
    bool mount_horse(uint32_t horse);
    // Steigt ab; das Pferd steht daneben. false, wenn der Held nicht reitet.
    bool dismount();
    // Sein Pferd stirbt unter ihm (tödlicher Schlag, 0x56F8DB) oder er fällt: der Reiter liegt am Boden.
    void throw_off(bool horse_dies);
    // Tödlicher Schlag auf den Reiter: er behält 1 Leben, das Pferd fällt (0x56F8DB). damage wird gekürzt; false ohne
    // Pferd.
    bool absorb_lethal(int& damage, int health);
    // Ruf (Taste am Pferdeknopf, 0x530D68): das Pferd kommt an die Seite des Helden.
    bool call();

    // Je Bild nach Kreaturen und Kampf: das Pferd unter dem Reiter, Stall nachfüllen.
    void update(double dt);

    // ---- Spielstand (game/horses_save.cpp) ----
    SaveSection save() const;
    struct Stage {
        bool present = false;
        std::map<uint32_t, HorseInfo> info;
        std::vector<Stall> stalls;
        uint32_t own = 0, mount = 0;
    };
    static Stage read(ByteView body);
    void apply(Stage st);

    // Nach einem Stand des Originals: der Held sitzt auf diesem Pferd (Kreatur schon angelegt).
    void restore_riding(uint32_t horse);
    // Dasselbe, wenn nur der Typ des Pferdes bekannt ist (OriginalHero::horse_type): es entsteht unter dem Helden, mit
    // Klasse 1 und Stufe 1, weil der Stand beides an keiner gelesenen Stelle zeigt. false: kein Pferdetyp.
    bool restore_original_mount(int32_t type);
    // Nach dem Laden eines neuen Stands ohne Stall und Reiter.
    void reset();

private:
    void link_owner(Creature& horse);
    void release_own();
    void set_rider(bool on, const Creature* horse);
    void put_beside(Creature& horse) const;
    void restock();
    Creature* creature(uint32_t id) const;

    GameSession& s_;
    std::map<uint32_t, HorseInfo> info_;
    std::vector<Stall> stalls_;
    uint32_t own_ = 0, mount_ = 0;
    double stall_timer_ = 0;
    // Tempo des Helden zu Fuß, damit das Absteigen es zurückgibt.
    double foot_run_ = 0, foot_walk_ = 0, foot_clip_ = 0;
};

}  // namespace sacred::game
