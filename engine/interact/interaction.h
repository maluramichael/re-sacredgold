#pragma once
// Interaktion mit der Welt (Paket interact, docs/module-interact.md): Klick auf Kreaturen, Behälter, Türen und
// liegende Gegenstände, der Held läuft hin und handelt; Dialoge der Skripte (Dialog:<name>, Popup) mit Text und
// Knöpfen; Auslöser der Skripte (Türzellen, Auslöseflächen der Höhlen- und Verlieseingänge mit ihren Teleports);
// Behälter öffnen und ihren Inhalt auf den Boden werfen; Aufheben in eine Gegenstandsablage; Questzustand.
// Ohne Windows-Header und ohne Renderer: die Darstellung (app/interact_view) liest den Zustand und ruft die
// Befehle; die Tests laufen ohne Fenster.
//
// Einbau: Interaction vor dem ersten GameSession::load_step anlegen (hängt sich als ScriptHooks an den Skript-Host
// und als DoorQuery an das Gelände), nach jedem GameSession::update einmal update(dt) rufen.
//
// Herkunft des Verhaltens: OpenSacred docs/re/netscript.md ("Dialogues", "Base triggers", "Order traps"),
// docs/re/containers.md, docs/re/movement.md ("The cursor's point": treppe.bin), docs/re/fight.md ("Doors in the
// way"), docs/re/ai.md ("Houses and doors"); dort am Code der GOG-Exe gelesen. Abweichungen und Vermutetes stehen
// an den Stellen und in docs/module-interact.md.
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/script_hooks.h"
#include "game/session.h"
#include "interact/chest_fill.h"
#include "interact/horse.h"
#include "interact/master.h"
#include "interact/portals.h"
#include "interact/quests.h"
#include "interact/smith.h"
#include "interact/trade.h"
#include "interact/triggers.h"

namespace sacred::interact {

// Schnittstelle zum Inventar: das Paket hud baut game::HeroInventory; bis dahin nimmt ItemBag alles auf.
// Ein Adapter leitet take_item an HeroInventory::add_item weiter (docs/module-interact.md "Integration").
class ItemSink {
public:
    virtual ~ItemSink() = default;
    // false: kein Platz, der Gegenstand bleibt liegen.
    virtual bool take_item(const LootItem& item) = 0;
    virtual void take_gold(int64_t amount) = 0;
    virtual int64_t gold() const = 0;
};

class ItemBag final : public ItemSink {
public:
    bool take_item(const LootItem& item) override {
        items_.push_back(item);
        return true;
    }
    void take_gold(int64_t amount) override { gold_ += amount; }
    const std::vector<LootItem>& items() const { return items_; }
    int64_t gold() const override { return gold_; }

private:
    std::vector<LootItem> items_;
    int64_t gold_ = 0;
};

struct DialogButton {
    std::string label_key;  // "res:1024" oder Schlüssel
    std::string function;
};

// Inhalt des Dialogfensters (OpenSacred "The window and its buttons"): Sprecher (Schlüssel der Kreatur), Texte in
// Reihenfolge, bis zu fünf Knöpfe (gezeigt die ersten vier), Töne des Fensters.
struct DialogWindow {
    bool open = false;
    uint32_t speaker = 0;     // Kreatur, 0 = der Held selbst (Popup, Fenster ohne Namen)
    std::string speaker_key;  // CreateNPC 01, z. B. "res:17442"
    int32_t speaker_type = -1;
    std::string dialog;  // Name des Dialogeintrags
    int image = 0;       // Bild des Eintrags (+0x48)
    std::vector<std::string> text_keys;
    std::vector<DialogButton> buttons;
    std::vector<std::string> sounds;
    uint32_t serial = 0;   // wächst mit jedem Fenster
    bool removed = false;  // DelDlg lief
};

// Meldungszeile (InfoPlayer 0 bis 3) oder Sprechblase über einer Kreatur.
struct InfoLine {
    std::string key;
    double until = 0;
    uint32_t creature = 0;  // != 0: über dieser Kreatur
    std::string literal;    // fertiger Text statt key (Zählzeilen von SetOnKill und SetOnCollect)
};

// Klickfläche eines Skripts (MouseEvent 94, MachVersteck 140; Eintrag 0x58 Byte bei +0x370).
struct MouseEventEntry {
    game::CellPos cell;
    int uses = 0;               // 1 mit 66 und bei Verstecken, sonst 16.000 (zählt dann nicht)
    int box[4] = {0, 0, 0, 0};  // Rechteck in Weltpixeln um den Punkt der Zelle, alle 0: die Zelle selbst
    int flags = -1;             // 1 (10) blinkt nicht, 2 (0F) Versteck
    std::string text, function;
};

enum class ActionKind : uint8_t { None, Talk, Use, PickUp, Collect, Event };

struct GroundItem {
    uint32_t object = 0;  // WorldObject in der Population (gezeichnet über das Modell des Typs)
    LootItem item;
    // scripted: von einem Skript gelegt (CreateObj), mit Name 01, Funktion 41 beim Aufheben und 8E Questgegenstand.
    bool scripted = false;
    std::string name, take;
    bool quest = false;
    // Mehrspieler: Kennung des Gegenstands beim Host (nur beim Spieler, der Gegenstand liegt dort und wird beim Host
    // beansprucht); 0 ein eigener Gegenstand dieser Engine.
    uint32_t remote = 0;
    double x = 0, y = 0;  // Ort in Welteinheiten und Ebene (für die Beute der Mitspieler)
    int floor = 0;
};

struct InteractStats {
    uint64_t talks = 0, windows = 0, buttons = 0, popups = 0;
    uint64_t opened = 0, items_dropped = 0, picked = 0;
    uint64_t doors = 0, base_fired = 0, stairs_redirects = 0;
    uint64_t fill_records = 0;
    uint64_t events = 0;  // ausgelöste Klickflächen
};

class Interaction final : public game::ScriptHooks {
public:
    explicit Interaction(game::GameSession& s);
    ~Interaction() override;
    Interaction(const Interaction&) = delete;
    Interaction& operator=(const Interaction&) = delete;

    // Nach jedem GameSession::update.
    void update(double dt);
    // GameActive 0 hält die Spielzeit an (OpenSacred "Other records"); der Aufrufer überspringt dann update.
    bool paused() const { return paused_; }

    // ---- Befehle des Spielers ----
    // Klick auf eine Kreatur: mit Dialog hingehen und sprechen. false: nichts zu tun (z. B. Gegner ohne Dialog).
    bool click_creature(uint32_t id);
    // Whether a click on the creature does anything: dialogue, merchant, smith, combat master or horse.
    bool can_click(const game::Creature& c) const;
    // Klick auf ein Objekt: Behälter öffnen, Tür bedienen, Gegenstand aufheben. false: kein benutzbares Objekt.
    bool click_object(uint32_t id);
    void collect(int filter);
    uint32_t take_collect_voice();
    // Klick auf eine Zelle: treppe.bin lenkt um, dann laufen. Bricht eine anstehende Handlung ab.
    // point: Zielpunkt in Welteinheiten (game::click_point), sonst die Mitte der Zelle.
    bool click_cell(const game::CellPos& c, const game::WayPoint* point = nullptr, game::Gait gait = game::Gait::Run);
    // Knopf des offenen Fensters (0..3) oder Fenster ohne Knöpfe schließen.
    void choose(int button);
    void dismiss();
    // Wegpunkte (portals.h): Zeile des Auswahlfensters wählen (false: kein Fenster, Ziel fehlt oder ist nicht
    // freigeschaltet), Fenster schließen, Klick auf ein Tor (hingehen; steht er darauf, die Liste öffnen).
    bool use_portal(int id);
    void close_portals() { portals_.open = false; }
    bool click_gate(uint32_t object);
    const PortalMenu& portal_menu() const { return portals_; }

    // ---- Klickflächen der Skripte (item_records.cpp) ----
    const std::map<uint64_t, MouseEventEntry>& mouse_events() const { return events_; }
    // Ohne Rechteck an dieser Zelle bzw. mit Rechteck unter dem Bildpunkt, sonst nullptr.
    const MouseEventEntry* event_at(const game::CellPos& cell) const;
    const MouseEventEntry* boxed_event_at(const game::View& v, double sx, double sy) const;
    // Hingehen und die Funktion ausführen. false: dort liegt nichts. click_event_at nimmt erst ein Rechteck unter dem
    // Bildpunkt, sonst die Fläche der Zelle unter dem Zeiger (nullptr: keine) auf der Ebene des Helden.
    bool click_event(const game::CellPos& cell);
    bool click_event_at(const game::View& v, double sx, double sy, const game::CellPos* cell);
    void add_mouse_event(MouseEventEntry e);
    void clear_mouse_events() { events_.clear(); }

    // ---- Händler (interact/trade.cpp) ----
    // Kreatur, die ohne Gespräch gleich Inventar und Händlerfenster öffnet.
    bool is_trader(const game::Creature& c) const;
    bool trading() const { return trade_.creature != 0; }
    void end_trade() { trade_.creature = 0; }
    TradeState& trade() { return trade_; }
    const TradeState& trade() const { return trade_; }
    const rules::LootTables& loot_tables() { return loot(); }

    // ---- Combat master (interact/master.cpp) ----
    bool is_master(const game::Creature& c) const;
    bool mastering() const { return master_.open; }
    void end_master();
    MasterState& master() { return master_; }
    const MasterState& master() const { return master_; }

    // ---- Schmied (interact/smith.cpp) ----
    bool is_smith(const game::Creature& c) const;
    bool smithing() const { return smith_.open; }
    // Der Zwerg als sein eigener Schmied (Knopf im Ausrüstungsfenster).
    bool open_own_smithy();
    // Fenster zu: Werkbank zurück in den Rucksack, der Rest auf den Boden.
    void end_smith();
    void drop_smith_items(const std::vector<game::InventoryItem>& items);
    SmithState& smith() { return smith_; }
    const SmithState& smith() const { return smith_; }

    // ---- Pferde (interact/horse.cpp) ----
    // Pferdehändler, feiles oder frei zu reitendes Pferd: ein Klick darauf hat eine Folge.
    bool is_horse_target(const game::Creature& c) const;
    bool horse_window_open() const { return horse_.open; }
    const HorseWindowState& horse_window() const { return horse_; }
    void end_horse() { horse_.open = false; }
    // Der Knopf Kaufen (auf einem Pferd) oder Verkaufen (auf dem Händler) und der Knopf Heilen; das Fenster schließt
    // nach dem Handel.
    bool horse_deal();
    bool horse_heal();
    // Das Pferd unter dem Zeiger besteigen oder, wer reitet, absteigen (Umschalt und Klick auf das Pferd).
    bool mount_horse_now(uint32_t horse);
    game::MountResult last_mount() const { return last_mount_; }
    // Pferdetaste (H, an Stelle des Knopfs der Bildnisspalte 0x6D6C70): im Sattel absteigen (im Stehen), sonst das
    // eigene Pferd besteigen, wenn es näher als 250 steht, sonst rufen (0x530D68).
    bool horse_key();

    // ---- Zustand für Darstellung und Tests ----
    const DialogWindow& window() const { return window_; }
    bool window_open() const { return window_.open; }
    // Solange ein Fenster offen ist, handelt der Held auf keinen Klick in die Welt (OpenSacred, gesehen).
    bool blocks_world() const { return window_.open || horse_.open; }
    ActionKind pending() const { return action_; }
    uint32_t pending_target() const { return target_; }

    // Dialog einer Kreatur (eigener oder SetRgnDialog), leer ohne.
    std::string talk_of(const game::Creature& c) const;
    // Symbol über dem Kopf: -1 keins, sonst Bild des Dialogeintrags (8, 13, 126 zeigen nichts).
    int talk_icon(const game::Creature& c) const;
    bool usable_object(const game::WorldObject& o) const;
    bool container_emptied(const game::WorldObject& o) const;
    const GroundItem* ground_item(uint32_t object) const;
    const std::vector<GroundItem>& ground_items() const { return ground_; }

    // Texte: Schlüssel über global.res ("res:<zahl>" über die Zahl, sonst der Hash des Namens); display_text
    // macht aus <n> Zeilenumbrüche und lässt nur Farbmarken für einzelne Wörter stehen.
    std::string text(const std::string& key) const;
    std::string display_text(const std::string& key) const;
    // Derselbe Text in Abschnitten gleicher Farbe: "<color=AARRGGBB>" färbt alles Folgende (belegt am ersten Fenster:
    // Überschrift weiß, nach der Marke gelb), color 0 ist die Vorgabe des Fensters.
    struct TextRun {
        std::string text;
        uint32_t color = 0;
    };
    std::vector<TextRun> display_runs(const std::string& key) const;
    std::string creature_name(const game::Creature& c) const;
    std::string object_name(const game::WorldObject& o) const;
    std::string item_name(const LootItem& it) const;

    const std::deque<InfoLine>& info_lines() const { return info_; }
    const QuestJournal& journal() const { return journal_; }
    // Ziel der Kompassnadel in Welteinheiten: das der neuesten Hauptquest (Nummer unter 100), solange sie offen ist
    // (interface.md "The markers", 0x4A5980, Marke 0). false ohne Ziel.
    bool compass_target(double& ux, double& uy) const;
    const TriggerSet& triggers() const { return triggers_; }
    TriggerSet& triggers() { return triggers_; }
    const std::set<int32_t>& teleporters() const { return teleporters_; }
    const InteractStats& stats() const { return stats_; }

    void set_sink(ItemSink* sink) { sink_ = sink ? sink : &bag_; }
    ItemBag& bag() { return bag_; }
    // true, wenn eine eigene Ablage gesetzt ist (Inventar des Helden, engine/hud/hero_item_sink.h).
    bool external_sink() const { return sink_ != &bag_; }
    // Ausgeführte Funktionen der Auslöseflächen (Namen) seit dem Start, für Tests und Log.
    const std::vector<std::string>& fired() const { return fired_; }
    // Ziel der Umlenkung aus treppe.bin für eine Zelle; false ohne Eintrag.
    bool stair_target(const game::CellPos& c, game::CellPos& out) const;

    // Für Tests: sofort sprechen bzw. benutzen, ohne hinzulaufen.
    bool talk_now(uint32_t creature);
    bool use_now(uint32_t object);
    bool popup_now(const std::string& dialog);

    // Spielstand des Originals (original_world.h): den Behälter dieses Typs auf dieser Zelle als geleert vormerken,
    // auch wenn er erst später entsteht.
    void restore_emptied(int32_t type, int cx, int cy, int floor) {
        emptied_.insert(container_key(type, cx, cy, floor));
    }
    // Türen und Behälter sofort nach ihrem Zustand stellen (sonst beim nächsten update).
    void sync_poses();
    // Bild über der Kreatur mit diesem Dialog (wie SetIcon).
    void restore_icon(const std::string& dialog, int image);
    // Questbuch: genau diese Quests sind angenommen (quests.h).
    void restore_journal(const std::vector<QuestRecord>& accepted) { journal_.restore_accepted(accepted); }
    // List of the main quest items, and a name condition 3A finds with the hero (original_quest_items.h).
    void restore_quest_items(const std::vector<QuestItem>& items) { journal_.restore_items(items); }
    void restore_held(const std::string& name);
    // Einen liegenden Gegenstand an den Punkt (px, py) stellen, ungedreht.
    void restore_ground_item(const LootItem& item, double px, double py, int floor) {
        add_ground_item(item, px, py, floor, Vec3{});
    }
    // Dasselbe für einen, den ein Skript gelegt hat: Name 01, Funktion 41 und 8E seines Datensatzes.
    void restore_ground_item(const LootItem& item, double px, double py, int floor, const std::string& name,
                             const std::string& take, bool quest_item) {
        add_ground_item(item, px, py, floor, Vec3{});
        GroundItem& g = ground_.back();
        g.scripted = true;
        g.name = name;
        g.take = take;
        g.quest = quest_item;
    }
    // Ein Skriptgegenstand, den ein Spielstand des Originals schon aufgehoben hat: er geht ohne Funktion 41, sein
    // Name bleibt für die Bedingung 3A.
    void restore_picked(uint32_t object_id);

    // Beute einer Kreatur (Paket combat, docs/module-combat.md "Beute"): legt die Gegenstände als Bodengegenstände
    // um (x, y) ab. update() holt die Beute des Kampfs (Combat::take_drops) selbst ab.
    void drop_loot(const std::vector<LootItem>& items, double x, double y, int floor);
    // The hero throws an item down (0x611620): middle of the free cell next to him, first the one towards (x, y).
    void throw_down(const LootItem& item, double x, double y);

    // ---- Mehrspieler (interaction_remote.cpp, coop/net_world.h): geteilte Beute mit dem Host als Schiedsrichter ----
    // Spieler: Klick auf einen Gegenstand, der beim Host liegt, meldet ihn dem Haken (Kennung beim Host) statt ihn zu
    // nehmen; der Host antwortet mit finish_claim.
    using ClaimHook = std::function<void(uint32_t remote)>;
    void set_claim_hook(ClaimHook f) { claim_hook_ = std::move(f); }
    // Spieler: einen Gegenstand des Hosts hinlegen (ungedreht); false, wenn er schon liegt.
    bool add_remote_item(uint32_t remote, const LootItem& item, double x, double y, int floor);
    // Spieler: der Host hat ihn weggenommen; false, wenn er nicht lag.
    bool remove_remote_item(uint32_t remote);
    // Alle Abbilder weg (neue Epoche, Sitzung vorbei): ein Gegenstand des Hosts gehört dem Spieler erst nach dem
    // Anspruch.
    void remove_all_remote_items();
    // Spieler: Antwort des Hosts auf einen Anspruch. Gewährt: der Gegenstand (Gold) geht in die Ablage des Spielers,
    // ohne Platz bleibt er als eigener liegen. Abgelehnt: der Gegenstand geht weg (jemand war schneller).
    void finish_claim(uint32_t remote, bool granted, const LootItem& item);
    // Host: einen liegenden Gegenstand (nicht von einem Skript gelegt, kein Questgegenstand) einem Spieler geben, der
    // bei (px, py) auf Ebene floor steht und höchstens reach entfernt ist. Er verschwindet vom Boden.
    bool hand_over_item(uint32_t object, double px, double py, int floor, double reach, LootItem* out);
    // Der Host hat den Anspruch abgelehnt, der Gegenstand liegt aber noch (zu weit weg): wieder anklickbar.
    void forget_claim(uint32_t remote) { claims_.erase(remote); }

    // ---- game::ScriptHooks ----
    void hook_dialog_text(const std::string& key, bool append, const script::CallContext& ctx) override;
    void hook_dialog_button(const std::string& label, const std::string& function,
                            const script::CallContext& ctx) override;
    void hook_open_dialog(const std::string& name, const script::CallContext& ctx) override;
    void hook_remove_dialog(const script::CallContext& ctx) override;
    void hook_play_sound(const std::string& name, const script::CallContext& ctx) override;
    void hook_quest_log(int32_t quest, int32_t kind, const std::string& text_key) override;
    void hook_quest_event(int32_t quest, script::QuestEvent ev) override;
    void hook_object_placed(uint32_t object, const std::string& name, const std::string& function,
                            bool quest_item) override;
    void hook_remove_object(const std::string& name) override;
    bool hook_world_record(const script::Record& r, const script::CallContext& ctx) override;
    int hook_condition(const script::Operand& op, const script::CallContext& ctx) override;

private:
    friend struct InteractionSaver;  // Spielstand (interact_save.h)
    struct DialogEntry {
        std::string name;
        int function = 0;
        int image = 0;
    };
    const DialogEntry* dialog_entry(const std::string& name);
    int dialog_function(const std::string& name);
    bool run_talk(uint32_t creature, const std::string& dialog);
    bool open_trade(uint32_t creature);
    // Schließt den Handel, wenn der Händler fort ist oder ein Dialogfenster kam.
    void check_trade();
    bool open_smith(uint32_t creature);
    void check_smith();
    bool open_master(uint32_t creature);
    void check_master();
    // Items that found no room: at the creature's feet, without one at the hero's.
    void drop_at_creature(const std::vector<game::InventoryItem>& items, uint32_t creature_id);
    bool open_horse(uint32_t creature);
    void check_horse();
    void fire_box(const TriggerBox& b);
    void act(ActionKind k, uint32_t target);
    bool open_container(game::WorldObject& o);
    bool toggle_door(game::WorldObject& o);
    bool pick_up(uint32_t object);
    // Ein Objekt der Welt, das ein Gegenstand ist, als liegend führen (sonst nichts).
    void adopt_item(game::WorldObject& o, const std::string& name, const std::string& function, bool quest_item);
    LootItem plain_item(int32_t type);
    // Gegenstand eines Skripts an die Ablage, ohne Platz auf den Boden.
    void receive(const game::GivenItem& given);
    void drop_items(const std::vector<LootItem>& items, double from_x, double from_y);
    // Legt einen Gegenstand als liegendes Objekt am Punkt (px, py) ab, gedreht um tilt.
    void add_ground_item(const LootItem& item, double px, double py, int floor, Vec3 tilt);
    // The weapons of 1013: listed as ground items under their object, then moved to where they landed.
    void take_thrown_weapons();
    void list_ground_item(const GroundItem& g);
    void set_object_state(const script::Record& r);
    static uint64_t event_key(const game::CellPos& cell);
    bool item_record(const script::Record& r, const script::CallContext& ctx);
    bool compass_record(const script::Record& r, const script::CallContext& ctx);
    bool base_trigger_record(const script::Record& r);
    bool fill_chest_record(const script::Record& r);
    bool talk_to_record(const script::Record& r);
    bool info_player_record(const script::Record& r);
    bool reward(int flags, int value, int step);  // Gewinn (125)
    void walk_to_event();
    void shift_to_walkable(const game::CellPos& cell, double& ux, double& uy);
    // A walkable cell next to cell, first the one in the direction (dx, dy); cell itself if all eight are closed.
    game::CellPos free_neighbour(const game::CellPos& cell, double dx, double dy);
    void run_event(uint64_t key);
    void show_count_notices();
    void push_info(InfoLine l);
    game::Creature* creature(uint32_t id);
    game::WorldObject* object(uint32_t id);
    bool walk_near(double ux, double uy, int floor);
    bool continue_walk();
    bool door_point(const game::WorldObject& o, double& ux, double& uy, int& floor);
    double hero_distance(double ux, double uy) const;
    static std::string container_key(int32_t type, int cx, int cy, int floor);
    const rules::LootTables& loot();

    game::GameSession& s_;
    struct ObjectState {
        uint8_t lock = 0, motion = 0;  // SetObjState tags, zero leaves that part alone
    };
    void apply_object_state(game::WorldObject& object, ObjectState state);
    std::map<std::string, ObjectState> pending_objects_;
    TriggerSet triggers_;
    QuestJournal journal_;
    ItemBag bag_;
    ItemSink* sink_ = &bag_;
    std::unique_ptr<rules::LootTables> loot_;
    SmithState smith_;
    MasterState master_;
    HorseWindowState horse_;
    game::MountResult last_mount_ = game::MountResult::Ok;
    TradeState trade_;

    // Dialog
    DialogWindow window_;
    DialogWindow collect_;
    bool collecting_ = false;
    uint32_t serial_ = 0;
    std::deque<std::string> popups_;
    std::deque<uint32_t> talks_;                     // NPC_TalkTo mit dem Helden
    std::map<std::string, int> icons_;               // SetIcon je Dialogname (klein)
    std::map<int32_t, std::string> region_dialogs_;  // SetRgnDialog: Typ -> Dialog (Region 0)
    std::vector<DialogEntry> entries_;
    size_t entries_from_ = 0;  // so viele Einträge der Tabelle sind gelesen

    // Behälter
    bool filling_ = false;
    std::vector<FillOrder> orders_;
    SpawnItemBalance spawn_balance_;
    std::set<std::string> emptied_;
    std::vector<GroundItem> ground_;
    std::unordered_map<uint32_t, size_t> ground_index_;
    ClaimHook claim_hook_;
    std::map<uint32_t, double> claims_;  // Anspruch beim Host seit (Spielzeit), gegen Wiederholungen
    void remove_ground(uint32_t object);
    std::set<std::string> held_;  // Namen (klein) der aufgehobenen und erhaltenen Skriptgegenstände, Bedingung 3A

    std::map<uint64_t, MouseEventEntry> events_;
    uint64_t event_target_ = 0;

    // Handlung
    static constexpr double kPickRange = 80.0;
    int collect_filter_ = 0;
    uint32_t collect_voice_ = 0;
    ActionKind action_ = ActionKind::None;
    uint32_t target_ = 0;
    double action_time_ = 0;
    double goal_x_ = 0, goal_y_ = 0;
    int goal_floor_ = 0, legs_ = 0;

    std::deque<InfoLine> info_;
    std::set<int32_t> teleporters_;
    PortalMenu portals_;
    bool teleporter_record(const script::Record& r);  // Befehl 130
    void open_portals(bool underworld);
    void update_portals();
    std::vector<std::string> fired_;
    int64_t last_gold_ = 0;
    double sync_timer_ = 0;
    bool paused_ = false;
    InteractStats stats_;
};

}  // namespace sacred::interact
