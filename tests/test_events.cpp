// Ereignisbus (events/events.h, Karte #3344): Reihenfolge, mehrere Abonnenten, Abmelden, Verteilen ohne Fenster.
#include <string>
#include <vector>

#include "check.h"
#include "events/events.h"

using namespace sacred;
using sacred::test::check;

namespace {

events::Kill hero_kill(int type, int level) {
    events::Kill k;
    k.creature_type = type;
    k.level = level;
    k.by_hero = true;
    return k;
}

std::string name_of(const events::Event& e) {
    if (std::holds_alternative<events::Kill>(e)) return "kill";
    if (std::holds_alternative<events::HeroDeath>(e)) return "death";
    if (std::holds_alternative<events::LevelUp>(e)) return "level";
    if (std::holds_alternative<events::QuestSolved>(e)) return "quest";
    if (std::holds_alternative<events::ItemFound>(e)) return "item";
    if (std::holds_alternative<events::RegionEntered>(e)) return "region";
    return "gold";
}

}  // namespace

SACRED_TEST(events_order_and_types) {
    events::Bus bus;
    std::vector<std::string> seen;
    bus.subscribe([&](const events::Event& e) { seen.push_back(name_of(e)); });
    bus.emit(hero_kill(12, 5));
    bus.emit(events::LevelUp{4, 5});
    bus.emit(events::QuestSolved{7});
    bus.emit(events::ItemFound{3015, 5, 10});
    bus.emit(events::RegionEntered{2});
    bus.emit(events::GoldChanged{10, 30});
    bus.emit(events::HeroDeath{5});
    const std::vector<std::string> want = {"kill", "level", "quest", "item", "region", "gold", "death"};
    check(seen == want, "alle sieben Ereignisse in der Reihenfolge des Aufrufs");
    check(bus.emitted() == 7, "sieben angenommene Ereignisse gezählt");
}

SACRED_TEST(events_payload) {
    events::Bus bus;
    events::Kill got;
    events::Kill sent = hero_kill(42, 17);
    sent.boss = true;
    int kills = 0;
    bus.on<events::Kill>([&](const events::Kill& k) {
        got = k;
        ++kills;
    });
    bus.emit(events::LevelUp{1, 2});  // anderer Typ: kein Aufruf
    bus.emit(sent);
    check(kills == 1 && got.creature_type == 42 && got.level == 17 && got.by_hero && got.boss && !got.champion,
          "typisierter Abonnent sieht nur Kills, mit allen Feldern");
}

SACRED_TEST(events_many_subscribers) {
    events::Bus bus;
    std::string trail;
    bus.subscribe([&](const events::Event&) { trail += 'a'; });
    bus.subscribe([&](const events::Event&) { trail += 'b'; });
    bus.subscribe([&](const events::Event&) { trail += 'c'; });
    bus.emit(events::QuestSolved{1});
    bus.emit(events::QuestSolved{2});
    check(trail == "abcabc", "jeder Abonnent bekommt jedes Ereignis, in der Reihenfolge der Anmeldung");
    check(bus.subscribers() == 3, "drei Abonnenten");
}

SACRED_TEST(events_unsubscribe) {
    events::Bus bus;
    int a = 0, b = 0;
    const events::Bus::Id ia = bus.subscribe([&](const events::Event&) { ++a; });
    bus.subscribe([&](const events::Event&) { ++b; });
    bus.emit(events::HeroDeath{1});
    bus.unsubscribe(ia);
    bus.unsubscribe(ia);   // doppelt und unbekannt tun nichts
    bus.unsubscribe(999);  // nie vergeben
    bus.emit(events::HeroDeath{1});
    check(a == 1 && b == 2, "abgemeldeter Abonnent hört auf, der andere nicht");
    check(bus.subscribers() == 1, "ein Abonnent bleibt");
}

SACRED_TEST(events_unsubscribe_while_dispatching) {
    events::Bus bus;
    int first = 0, second = 0;
    events::Bus::Id self = 0;
    self = bus.subscribe([&](const events::Event&) {
        ++first;
        bus.unsubscribe(self);  // meldet sich im eigenen Aufruf ab und läuft trotzdem zu Ende
        ++first;
    });
    bus.subscribe([&](const events::Event&) { ++second; });
    bus.emit(events::HeroDeath{1});
    bus.emit(events::HeroDeath{1});
    check(first == 2 && second == 2,
          "Abmelden im eigenen Aufruf: dieser läuft zu Ende, der nächste Abonnent hört weiter");
    check(bus.subscribers() == 1, "nur der zweite bleibt");
}

SACRED_TEST(events_subscribe_while_dispatching) {
    events::Bus bus;
    int late = 0;
    bool added = false;
    bus.subscribe([&](const events::Event&) {
        if (added) return;
        added = true;
        bus.subscribe([&](const events::Event&) { ++late; });
    });
    bus.emit(events::HeroDeath{1});
    check(late == 0, "ein beim Verteilen angemeldeter Abonnent sieht das laufende Ereignis nicht");
    bus.emit(events::HeroDeath{1});
    check(late == 1, "aber das nächste");
}

SACRED_TEST(events_emit_while_dispatching) {
    events::Bus bus;
    std::vector<std::string> seen;
    bus.subscribe([&](const events::Event& e) {
        seen.push_back("A:" + name_of(e));
        if (std::holds_alternative<events::Kill>(e)) bus.emit(events::LevelUp{1, 2});  // löst ein weiteres aus
    });
    bus.subscribe([&](const events::Event& e) { seen.push_back("B:" + name_of(e)); });
    bus.emit(hero_kill(1, 1));
    const std::vector<std::string> want = {"A:kill", "B:kill", "A:level", "B:level"};
    check(seen == want, "ein beim Verteilen ausgelöstes Ereignis wartet: alle sehen die Ereignisse gleich geordnet");
}

SACRED_TEST(events_paused_and_empty) {
    events::Bus bus;
    bus.emit(events::QuestSolved{1});
    check(bus.emitted() == 0, "ohne Abonnent wird nichts angenommen");
    int n = 0;
    bus.subscribe([&](const events::Event&) { ++n; });
    bus.set_paused(true);
    bus.emit(events::QuestSolved{1});
    check(n == 0 && bus.emitted() == 0 && bus.paused(), "angehalten: verworfen, nicht gezählt");
    bus.set_paused(false);
    bus.emit(events::QuestSolved{1});
    check(n == 1 && bus.emitted() == 1, "wieder an: kommt an");
}
