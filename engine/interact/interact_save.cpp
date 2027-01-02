#include "interact/interact_save.h"

#include <algorithm>
#include <map>
#include <stdexcept>

#include "game/cheat_mark.h"
#include "game/horses.h"
#include "game/save_io.h"
#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::interact {

// Zugriff auf das Innere von Interaction, TriggerSet und QuestJournal (friend), nur für Spielstände.
struct InteractionSaver {
    struct Stage {
        std::vector<GroundItem> ground;
        std::vector<Vec3> tilts;    // Lage je Eintrag von ground, leer in Ständen ohne sie
        bool has_scripted = false;  // dritter Anhang vorhanden
        std::set<std::string> held;
        std::set<std::string> emptied;
        std::map<std::string, int> icons;
        std::map<int32_t, std::string> region_dialogs;
        std::set<int32_t> teleporters;
        std::vector<QuestRecord> quests;
        std::vector<QuestItem> quest_items;
        int next_order = 0;
        int32_t active_main = 0;
        std::map<std::string, Interaction::ObjectState> pending_objects;
        std::vector<ScriptTrigger> triggers;
        std::vector<std::pair<uint64_t, uint32_t>> trigger_cells;
        std::map<int, std::vector<TriggerBox>> boxes;
        std::vector<std::pair<std::string, std::vector<int>>> bound;
        int64_t last_gold = 0;
    };

    static void write(game::SaveWriter& w, const Interaction& in);
    static Stage read(game::SaveReader& r);
    static void save_pending(const Interaction& in, std::vector<game::SaveSection>& extra);
    static void read_pending(Stage& st, ByteView data);
    static void apply(Interaction& in, Stage st);
    static void reset(Interaction& in);  // Flüchtiges
    static void forget_gold(Interaction& in) { in.last_gold_ = in.s_.host().gold(); }
};

namespace {

[[noreturn]] void bad(const std::string& m) {
    throw std::runtime_error(m);
}

}  // namespace

void InteractionSaver::write(game::SaveWriter& w, const Interaction& in) {
    w.count(in.ground_.size());
    for (const GroundItem& g : in.ground_) {
        w.u32(g.object);
        w.u32(g.item.type);
        w.i32(g.item.category);
        w.i32(g.item.gold);
        w.i32(g.item.level);
        w.boolean(g.item.made);
        game::write_values(w, g.item.values);
    }
    w.count(in.emptied_.size());
    for (const std::string& k : in.emptied_) w.str(k);
    w.count(in.icons_.size());
    for (const auto& kv : in.icons_) {
        w.str(kv.first);
        w.i32(kv.second);
    }
    w.count(in.region_dialogs_.size());
    for (const auto& kv : in.region_dialogs_) {
        w.i32(kv.first);
        w.str(kv.second);
    }
    w.count(in.teleporters_.size());
    for (int32_t t : in.teleporters_) w.i32(t);
    w.i64(in.last_gold_);

    w.i32(in.journal_.next_order_);
    w.count(in.journal_.quests_.size());
    for (const QuestRecord& q : in.journal_.quests_) {
        w.i32(q.id);
        w.i32(q.order);
        w.u8(uint8_t(q.state));
        w.str(q.title_key);
        w.count(q.line_keys.size());
        for (const std::string& l : q.line_keys) w.str(l);
        w.boolean(q.goal.cell);
        w.i32(q.goal.x);
        w.i32(q.goal.y);
        w.i32(q.goal.radius);
        w.str(q.goal.object);
    }

    const TriggerSet& t = in.triggers_;
    w.count(t.triggers_.size());
    for (const ScriptTrigger& s : t.triggers_) {
        w.str(s.name);
        w.u8(s.kind);
        w.u16(s.state);
        w.boolean(s.created);
        w.count(s.cells.size());
        for (const game::CellPos& c : s.cells) {
            w.i32(c.x);
            w.i32(c.y);
            w.i32(c.floor);
        }
    }
    std::vector<std::pair<uint64_t, size_t>> cells(t.cells_.begin(), t.cells_.end());
    std::sort(cells.begin(), cells.end());
    w.count(cells.size());
    for (const auto& kv : cells) {
        w.u64(kv.first);
        w.u32(uint32_t(kv.second));
    }
    w.count(t.boxes_.size());
    for (const auto& kv : t.boxes_) {
        w.i32(kv.first);
        w.count(kv.second.size());
        for (const TriggerBox& b : kv.second) {
            w.str(b.name);
            w.i32(b.x0);
            w.i32(b.y0);
            w.i32(b.x1);
            w.i32(b.y1);
            w.i32(b.layer);
        }
    }
    std::vector<std::pair<std::string, std::vector<int>>> bound(t.bound_.begin(), t.bound_.end());
    std::sort(bound.begin(), bound.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    w.count(bound.size());
    for (const auto& kv : bound) {
        w.str(kv.first);
        w.count(kv.second.size());
        for (int f : kv.second) w.i32(f);
    }
    // Anhang seit 06.12.2026: Lage der liegenden Gegenstände in der Reihenfolge von oben, fehlt in älteren Ständen.
    for (const GroundItem& g : in.ground_) {
        Vec3 tilt;
        for (const game::WorldObject& o : in.s_.population().objects())
            if (o.id == g.object) tilt = o.tilt;
        w.f32(tilt.x);
        w.f32(tilt.y);
        w.f32(tilt.z);
    }
    // Zweiter Anhang seit 07.12.2026: eigener Name und gesockelte Werte je liegendem Gegenstand.
    for (const GroundItem& g : in.ground_) {
        w.u32(g.item.name_key);
        w.count(g.item.socketed.size());
        for (const ItemValues& v : g.item.socketed) game::write_values(w, v);
    }
    // Dritter Anhang (Karte 3607): Skriptgegenstände am Boden und die Namen beim Helden.
    for (const GroundItem& g : in.ground_) {
        w.boolean(g.scripted);
        w.str(g.name);
        w.str(g.take);
        w.boolean(g.quest);
    }
    w.count(in.held_.size());
    for (const std::string& k : in.held_) w.str(k);
    // Vierter Anhang (Karte 3681): Kapitel je Quest in der Reihenfolge von oben, dann die Hauptquest-Gegenstände.
    for (const QuestRecord& q : in.journal_.quests_) w.i32(q.chapter);
    w.count(in.journal_.items_.size());
    for (const QuestItem& i : in.journal_.items_) {
        w.i32(i.type);
        w.str(i.key);
    }
    // Fünfter Anhang (Karte 3705): die aktive Hauptquest (ActivateQuest).
    w.i32(in.journal_.active_main_);
}

constexpr uint32_t kObjectStateTag = game::save_tag('O', 'B', 'J', 'S');

void InteractionSaver::save_pending(const Interaction& in, std::vector<game::SaveSection>& extra) {
    if (in.pending_objects_.empty()) return;
    game::SaveWriter w;
    w.count(in.pending_objects_.size());
    for (const auto& entry : in.pending_objects_) {
        w.str(entry.first);
        w.u8(entry.second.lock);
        w.u8(entry.second.motion);
    }
    extra.push_back({kObjectStateTag, w.take()});
}

void InteractionSaver::read_pending(Stage& st, ByteView data) {
    const ByteView body = game::find_save_section(data, kObjectStateTag);
    if (!body.data) return;
    game::SaveReader r(body);
    const size_t count = r.count(7);
    for (size_t i = 0; i < count; ++i) {
        const std::string name = r.str();
        const uint8_t lock = r.u8(), motion = r.u8();
        if (name.empty() || name.size() >= 64 || (!lock && !motion) || (lock && lock != 6 && lock != 7) ||
            (motion && motion != 0x0F && motion != 0x10) ||
            !st.pending_objects.emplace(name, Interaction::ObjectState{lock, motion}).second)
            bad("Invalid pending object state");
    }
    r.expect_end();
}

InteractionSaver::Stage InteractionSaver::read(game::SaveReader& r) {
    Stage st;
    const size_t ng = r.count(140);
    st.ground.resize(ng);
    for (GroundItem& g : st.ground) {
        g.object = r.u32();
        g.item.type = r.u32();
        g.item.category = r.i32();
        g.item.gold = r.i32();
        g.item.level = r.i32();
        g.item.made = r.boolean();
        g.item.values = game::read_values(r);
    }
    const size_t ne = r.count(4);
    for (size_t i = 0; i < ne; ++i) st.emptied.insert(r.str());
    const size_t ni = r.count(8);
    for (size_t i = 0; i < ni; ++i) {
        std::string k = r.str();
        st.icons[k] = r.i32();
    }
    const size_t nr = r.count(8);
    for (size_t i = 0; i < nr; ++i) {
        const int32_t k = r.i32();
        st.region_dialogs[k] = r.str();
    }
    const size_t nt = r.count(4);
    for (size_t i = 0; i < nt; ++i) st.teleporters.insert(r.i32());
    st.last_gold = r.i64();

    st.next_order = r.i32();
    const size_t nq = r.count(30);
    st.quests.resize(nq);
    for (QuestRecord& q : st.quests) {
        q.id = r.i32();
        q.order = r.i32();
        const uint8_t s = r.u8();
        if (s > uint8_t(QuestState::Lost)) bad("Ungültiger Zustand im Questbuch");
        q.state = QuestState(s);
        q.title_key = r.str();
        const size_t nl = r.count(4);
        q.line_keys.resize(nl);
        for (std::string& l : q.line_keys) l = r.str();
        q.goal.cell = r.boolean();
        q.goal.x = r.i32();
        q.goal.y = r.i32();
        q.goal.radius = r.i32();
        q.goal.object = r.str();
    }

    const size_t ntr = r.count(11);
    st.triggers.resize(ntr);
    for (ScriptTrigger& s : st.triggers) {
        s.name = r.str();
        s.kind = r.u8();
        s.state = r.u16();
        s.created = r.boolean();
        const size_t nc = r.count(12);
        s.cells.resize(nc);
        for (game::CellPos& c : s.cells) {
            c.x = r.i32();
            c.y = r.i32();
            c.floor = r.i32();
        }
    }
    const size_t ncell = r.count(12);
    st.trigger_cells.resize(ncell);
    for (auto& kv : st.trigger_cells) {
        kv.first = r.u64();
        kv.second = r.u32();
        if (kv.second >= st.triggers.size()) bad("Auslöserzelle verweist auf einen unbekannten Auslöser");
    }
    const size_t nb = r.count(8);
    for (size_t i = 0; i < nb; ++i) {
        const int key = r.i32();
        const size_t n = r.count(24);
        std::vector<TriggerBox>& list = st.boxes[key];
        list.resize(n);
        for (TriggerBox& b : list) {
            b.name = r.str();
            b.x0 = r.i32();
            b.y0 = r.i32();
            b.x1 = r.i32();
            b.y1 = r.i32();
            b.layer = r.i32();
        }
    }
    const size_t nbd = r.count(8);
    st.bound.resize(nbd);
    for (auto& kv : st.bound) {
        kv.first = r.str();
        const size_t n = r.count(4);
        kv.second.resize(n);
        for (int& f : kv.second) f = r.i32();
    }
    if (r.remaining()) {
        st.tilts.resize(st.ground.size());
        for (Vec3& t : st.tilts) {
            t.x = r.f32();
            t.y = r.f32();
            t.z = r.f32();
        }
    }
    if (r.remaining()) {
        for (GroundItem& g : st.ground) {
            g.item.name_key = r.u32();
            const size_t n = r.count(ItemValues::kSize);
            g.item.socketed.resize(n);
            for (ItemValues& v : g.item.socketed) v = game::read_values(r);
        }
    }
    if (r.remaining()) {
        st.has_scripted = true;
        for (GroundItem& g : st.ground) {
            g.scripted = r.boolean();
            g.name = r.str();
            g.take = r.str();
            g.quest = r.boolean();
        }
        const size_t n = r.count(4);
        for (size_t i = 0; i < n; ++i) st.held.insert(r.str());
    }
    if (r.remaining()) {
        for (QuestRecord& q : st.quests) q.chapter = r.i32();
        st.quest_items.resize(r.count(8));
        for (QuestItem& i : st.quest_items) {
            i.type = r.i32();
            i.key = r.str();
        }
    }
    if (r.remaining()) st.active_main = r.i32();
    return st;
}

void InteractionSaver::apply(Interaction& in, Stage st) {
    // Bodengegenstände, deren Objekt es nicht mehr gibt, fallen weg (ein Spielstand von Hand geändert).
    std::vector<GroundItem> ground;
    for (size_t i = 0; i < st.ground.size(); ++i) {
        game::WorldObject* o = in.object(st.ground[i].object);
        if (!o) continue;
        o->lying = true;
        o->tilt = i < st.tilts.size() ? st.tilts[i] : Vec3{};
        ground.push_back(st.ground[i]);
    }
    in.ground_ = std::move(ground);
    in.ground_index_.clear();
    for (size_t i = 0; i < in.ground_.size(); ++i) in.ground_index_[in.ground_[i].object] = i;
    in.held_ = std::move(st.held);
    // Ältere Stände: was Skripte in die Welt gelegt haben, stand nur als Objekt da und wird jetzt liegend.
    if (!st.has_scripted)
        for (game::WorldObject& o : in.s_.population().objects()) in.adopt_item(o, o.name, o.contents, false);
    in.emptied_ = std::move(st.emptied);
    in.icons_ = std::move(st.icons);
    in.region_dialogs_ = std::move(st.region_dialogs);
    in.teleporters_ = std::move(st.teleporters);
    in.last_gold_ = st.last_gold;

    in.journal_.quests_ = std::move(st.quests);
    in.journal_.items_ = std::move(st.quest_items);
    in.journal_.next_order_ = st.next_order;
    in.journal_.active_main_ = st.active_main;

    in.pending_objects_ = std::move(st.pending_objects);
    TriggerSet& t = in.triggers_;
    t.triggers_ = std::move(st.triggers);
    t.by_name_.clear();
    for (size_t i = 0; i < t.triggers_.size(); ++i) t.by_name_.emplace(TriggerSet::lower(t.triggers_[i].name), i);
    t.cells_.clear();
    for (const auto& kv : st.trigger_cells) t.cells_[kv.first] = kv.second;
    t.boxes_ = std::move(st.boxes);
    t.bound_.clear();
    for (auto& kv : st.bound) t.bound_[kv.first] = std::move(kv.second);

    reset(in);
}

// Flüchtiges: Fenster, Gespräche, Handlungen und Meldungen beginnen leer.
void InteractionSaver::reset(Interaction& in) {
    in.window_ = DialogWindow();
    in.collect_ = DialogWindow();
    in.collecting_ = false;
    in.popups_.clear();
    in.talks_.clear();
    in.entries_.clear();
    in.entries_from_ = 0;
    in.filling_ = false;
    in.orders_.clear();
    in.action_ = ActionKind::None;
    in.target_ = 0;
    in.action_time_ = 0;
    in.goal_floor_ = 0;
    in.legs_ = 0;
    in.info_.clear();
    in.paused_ = false;
    in.trade_ = TradeState();
    in.smith_ = SmithState();  // die Werkbank gehört zum verworfenen Stand
    in.horse_ = HorseWindowState();
}

void drop_pending(Interaction& in) {
    InteractionSaver::reset(in);
    // Gold, das Skripte beim Laden verteilt haben (AddGold), steckt im Stand schon drin.
    InteractionSaver::forget_gold(in);
}

game::SaveSection save_interaction(const Interaction& in) {
    game::SaveWriter w;
    InteractionSaver::write(w, in);
    game::SaveSection s;
    s.tag = kInteractSaveTag;
    s.data = w.take();
    return s;
}

namespace {

// Abschnitt ITEM: Zähler, Beute, Karte und Grundwerte der Skripte (game/script_items.h) und die Klickflächen.
constexpr uint32_t kItemSaveTag = game::save_tag('I', 'T', 'E', 'M');

struct ItemStage {
    bool present = false;  // ältere Stände: es bleibt, was das Startskript angelegt hat
    game::ItemScripts items;
    std::vector<MouseEventEntry> events;
};

game::SaveSection save_items(const game::GameSession& s, const Interaction& in) {
    const game::ItemScripts& items = s.host().item_scripts();
    game::SaveWriter w;
    for (const std::vector<game::CountEntry>* list : {&items.on_kill, &items.on_collect}) {
        w.count(list->size());
        for (const game::CountEntry& e : *list) {
            w.i32(e.type);
            w.i32(e.left);
            w.i32(e.asked);
            w.str(e.function);
        }
    }
    w.count(items.drops.size());
    for (const game::ScriptDrop& d : items.drops) {
        w.i32(d.creature);
        w.i32(d.item);
        w.i32(d.chance);
    }
    w.count(items.map_icons.size());
    for (const game::MapIcon& m : items.map_icons) {
        w.i32(m.x);
        w.i32(m.y);
        w.i32(m.a);
        w.i32(m.b);
        w.str(m.text);
    }
    w.count(items.base_values.size());
    for (const auto& kv : items.base_values) {
        w.u32(kv.first);
        for (int16_t v : kv.second) w.i16(v);
    }
    w.count(in.mouse_events().size());
    for (const auto& kv : in.mouse_events()) {
        const MouseEventEntry& e = kv.second;
        w.i32(e.cell.x);
        w.i32(e.cell.y);
        w.i32(e.cell.floor);
        w.i32(e.uses);
        for (int v : e.box) w.i32(v);
        w.i32(e.flags);
        w.str(e.text);
        w.str(e.function);
    }
    game::SaveSection out;
    out.tag = kItemSaveTag;
    out.data = w.take();
    return out;
}

ItemStage read_items(ByteView body) {
    ItemStage st;
    if (!body.data) return st;
    st.present = true;
    game::SaveReader r(body);
    for (std::vector<game::CountEntry>* list : {&st.items.on_kill, &st.items.on_collect}) {
        list->resize(r.count(16));
        for (game::CountEntry& e : *list) {
            e.type = r.i32();
            e.left = r.i32();
            e.asked = r.i32();
            e.function = r.str();
        }
    }
    st.items.drops.resize(r.count(12));
    for (game::ScriptDrop& d : st.items.drops) {
        d.creature = r.i32();
        d.item = r.i32();
        d.chance = r.i32();
    }
    st.items.map_icons.resize(r.count(20));
    for (game::MapIcon& m : st.items.map_icons) {
        m.x = r.i32();
        m.y = r.i32();
        m.a = r.i32();
        m.b = r.i32();
        m.text = r.str();
    }
    const size_t nb = r.count(16);
    for (size_t i = 0; i < nb; ++i) {
        const uint32_t id = r.u32();
        for (int16_t& v : st.items.base_values[id]) v = r.i16();
    }
    st.events.resize(r.count(44));
    for (MouseEventEntry& e : st.events) {
        e.cell.x = r.i32();
        e.cell.y = r.i32();
        e.cell.floor = r.i32();
        e.uses = r.i32();
        for (int& v : e.box) v = r.i32();
        e.flags = r.i32();
        e.text = r.str();
        e.function = r.str();
    }
    r.expect_end();
    return st;
}

void apply_items(game::GameSession& s, Interaction& in, ItemStage st) {
    if (!st.present) return;
    s.host().item_scripts() = std::move(st.items);
    in.clear_mouse_events();
    for (MouseEventEntry& e : st.events) in.add_mouse_event(std::move(e));
}

}  // namespace

std::vector<uint8_t> save_game(const game::GameSession& s, const Interaction& in) {
    std::vector<game::SaveSection> extra = {save_interaction(in), save_trade(s, in), save_items(s, in),
                                            s.horses().save()};
    InteractionSaver::save_pending(in, extra);
    if (s.cheated()) extra.push_back(game::cheat_mark_section());  // freiwillig: nur Stände mit Cheat tragen ihn
    if (!s.achievements().empty()) extra.push_back(s.achievements().section());  // freiwillig: nur mit Zählern
    return game::save_session(s, extra);
}

bool load_game(game::GameSession& s, Interaction& in, ByteView data, std::string* error) {
    try {
        InteractionSaver::Stage st;
        const ByteView body = game::find_save_section(data, kInteractSaveTag);
        const bool have = body.data != nullptr;
        if (have) {
            game::SaveReader r(body);
            st = InteractionSaver::read(r);
            InteractionSaver::read_pending(st, data);
            r.expect_end();
        }
        TradeStage trade = read_trade(game::find_save_section(data, kTradeSaveTag));
        ItemStage items = read_items(game::find_save_section(data, kItemSaveTag));
        game::Horses::Stage horses = game::Horses::read(game::find_save_section(data, game::kHorseSaveTag));
        const bool cheated = game::cheat_mark_in(data);
        game::Achievements::Stage achieved =
            game::Achievements::read(game::find_save_section(data, game::kAchievementSaveTag));
        if (!game::load_session_state(s, data, error)) return false;
        if (cheated) s.mark_cheated();
        s.achievements().apply(std::move(achieved));
        if (have) InteractionSaver::apply(in, std::move(st));
        apply_trade(s, in, std::move(trade));
        apply_items(s, in, std::move(items));
        s.horses().apply(std::move(horses));
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

}  // namespace sacred::interact
