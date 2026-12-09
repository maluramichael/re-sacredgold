#pragma once
// Ereignisbus des Spiels (Karte #3344, docs/module-events.md): kleine, getypte Ereignisse, die das Spiel an den Stellen
// meldet, an denen es sie ohnehin gibt (Kill, Tod des Helden, Stufenaufstieg, Quest erledigt, Gegenstand aufgehoben,
// Region betreten, Gold geändert). Abonnenten sind std::function; wer zuhört, entscheidet die Anwendung (Erfolge,
// später Sitzungsstatistik, Beute-Protokoll und Schadensanzeige). Der Bus kennt weder Fenster noch Sitzung noch ein
// anderes Paket der Engine: nur die Standardbibliothek, er liegt darum in der untersten Schicht.
//
// Regeln:
//   - Ohne Abonnenten (oder angehalten) tut emit nichts, auch nichts Hörbares oder Rechnendes: ein Sender darf sich
//     darauf verlassen, dass das Spiel ohne Zuhörer genau so läuft wie vorher (Beweislauf des Autopiloten).
//   - Die Reihenfolge ist die des Aufrufs: ein Ereignis, das ein Abonnent selbst auslöst, wartet, bis das laufende
//     verteilt ist, und alle Abonnenten sehen die Ereignisse in derselben Reihenfolge.
//   - Ein Abonnent darf sich beim Verteilen abmelden und neue anmelden; ein neuer sieht das laufende Ereignis nicht
//     mehr. emit ist nicht threadsicher (das Spiel läuft in einem Thread).
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace sacred::events {

// Eine Kreatur ist gefallen. by_hero: der eigene Held hat sie getötet (nur dann gehören Beute und Erfahrung ihm).
struct Kill {
    int32_t creature_type = 0;  // Typ der Kreatur (Creature.pak-Kennung)
    int level = 0;              // ihre Stufe im Kampf
    bool by_hero = false;
    bool boss = false;
    bool champion = false;
};

// Der Held ist gestorben (hero_level: seine Stufe).
struct HeroDeath {
    int hero_level = 0;
};

// Stufenaufstieg; from ist die Stufe davor, level die neue (bei mehreren Stufen auf einmal ein Ereignis).
struct LevelUp {
    int from = 0;
    int level = 0;
};

// Eine Quest ist erledigt (nicht verloren): Nummer wie im Skript.
struct QuestSolved {
    int32_t quest = 0;
};

// Der Held hat einen Gegenstand vom Boden aufgehoben (ohne Gold und Questgegenstände). quality 0 bis 15 wie in Bits
// 16 bis 19 der Flags des Wertesatzes (0 bis 4 weiß, 5 bis 11 blau, 12 bis 14 gelb, 15 golden), siehe hud/hud_text.h.
struct ItemFound {
    uint32_t type = 0;
    int quality = 0;
    int level = 0;
};

// Der Held betritt eine Region (Region<n>Enter lief), nicht bei jedem Sektorwechsel.
struct RegionEntered {
    int region = 0;
};

// Das Gold des Helden hat sich geändert (jede Quelle: Beute, Handel, Skript, Tod); before und after in Bronze.
struct GoldChanged {
    uint32_t before = 0;
    uint32_t after = 0;
};

using Event = std::variant<Kill, HeroDeath, LevelUp, QuestSolved, ItemFound, RegionEntered, GoldChanged>;

class Bus {
public:
    using Handler = std::function<void(const Event&)>;
    using Id = uint32_t;  // 0 ist keine gültige Anmeldung

    // Meldet einen Abonnenten für alle Ereignisse an. Er bekommt sie in der Reihenfolge des Aufrufs von emit.
    Id subscribe(Handler h) {
        slots_.push_back(Slot{++next_id_, std::make_shared<Handler>(std::move(h))});
        return next_id_;
    }
    // Nur die Ereignisse eines Typs (Kill, LevelUp ...): Id wie bei subscribe.
    template <class E, class F>
    Id on(F f) {
        return subscribe([f](const Event& e) {
            if (const E* hit = std::get_if<E>(&e)) f(*hit);
        });
    }
    // Meldet ab; auch mitten im Verteilen. Eine unbekannte Id tut nichts.
    void unsubscribe(Id id) {
        for (Slot& s : slots_)
            if (s.id == id) s.handler.reset();
        if (depth_ == 0) compact();
    }

    // Verteilt das Ereignis an alle Abonnenten; läuft schon eine Verteilung, reiht es sich dahinter ein.
    void emit(const Event& e) {
        if (paused_ || slots_.empty()) return;
        ++emitted_;
        if (depth_ > 0) {
            queue_.push_back(e);
            return;
        }
        deliver(e);
        while (!queue_.empty()) {
            const Event next = queue_.front();
            queue_.pop_front();
            deliver(next);
        }
    }

    // Angehalten (Ladevorgang, Hauptmenü): emit verwirft alles, ohne es zu zählen.
    void set_paused(bool on) { paused_ = on; }
    bool paused() const { return paused_; }
    size_t subscribers() const {
        size_t n = 0;
        for (const Slot& s : slots_) n += s.handler ? 1 : 0;
        return n;
    }
    // Wie viele Ereignisse angenommen wurden (für Tests und das Log).
    uint64_t emitted() const { return emitted_; }

private:
    struct Slot {
        Id id = 0;
        std::shared_ptr<Handler> handler;  // geteilt: ein Abonnent, der sich im eigenen Aufruf abmeldet, läuft zu Ende
    };
    void deliver(const Event& e) {
        ++depth_;
        // Nach Index: ein Abonnent darf beim Verteilen neue anmelden (der Vektor wächst), sie sehen dieses Ereignis
        // nicht mehr (count).
        const size_t count = slots_.size();
        for (size_t i = 0; i < count && i < slots_.size(); ++i) {
            const std::shared_ptr<Handler> h = slots_[i].handler;
            if (h) (*h)(e);
        }
        --depth_;
        if (depth_ == 0) compact();
    }
    void compact() {
        size_t out = 0;
        for (size_t i = 0; i < slots_.size(); ++i)
            if (slots_[i].handler) {
                if (out != i) slots_[out] = std::move(slots_[i]);
                ++out;
            }
        slots_.resize(out);
    }

    std::vector<Slot> slots_;
    std::deque<Event> queue_;
    Id next_id_ = 0;
    int depth_ = 0;
    bool paused_ = false;
    uint64_t emitted_ = 0;
};

}  // namespace sacred::events
