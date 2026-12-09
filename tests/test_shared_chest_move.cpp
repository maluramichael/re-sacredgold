// Gemeinsame Truhe (Karte 3349): Verschieben zwischen Rucksack und Truhe mit simuliertem Abbruch vor und nach jedem
// Schreiben. Maßstab ist die Platte: der Gegenstand steht nach jedem Abbruch mindestens einmal in der Truhendatei oder
// im Spielstand des Helden, höchstens zweimal.
#include <string>
#include <vector>

#include "check.h"
#include "game/shared_chest_move.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr uint32_t kTarget = 4242;

game::InventoryItem thing(uint32_t type, int w = 1, int h = 1) {
    game::InventoryItem it;
    it.type = type;
    it.category = 2;
    it.size.width = uint8_t(w);
    it.size.height = uint8_t(h);
    it.values.type = type;
    return it;
}

struct Crash {};

// Platte in Bytes und Zahl der Schreibvorgänge; crash_at: Nummer des Schreibvorgangs (1, 2), der abbricht, mit
// after: nachdem er geschrieben hat, sonst davor.
struct Disk {
    std::vector<uint8_t> chest;
    game::InventorySnapshot hero;
    int writes = 0, crash_at = 0;
    bool after = false, fail_chest = false, fail_hero = false;
};

game::ChestIo io_for(Disk& d, game::HeroInventory& inv) {
    game::ChestIo io;
    io.write_chest = [&d](game::SharedChest& c) {
        if (d.fail_chest) return false;
        if (++d.writes == d.crash_at && !d.after) throw Crash();
        d.chest = c.encode();
        if (d.writes == d.crash_at) throw Crash();
        return true;
    };
    io.save_hero = [&d, &inv]() {
        if (d.fail_hero) return false;
        if (++d.writes == d.crash_at && !d.after) throw Crash();
        d.hero = inv.snapshot();
        if (d.writes == d.crash_at) throw Crash();
        return true;
    };
    return io;
}

// Wie oft der Gegenstand auf der Platte steht: in der Truhendatei und im Spielstand des Helden.
int on_disk(const Disk& d, uint32_t type) {
    int n = 0;
    game::SharedChest c;
    if (!d.chest.empty() && c.decode(ByteView(d.chest.data(), d.chest.size()), nullptr))
        for (const game::ChestItem& i : c.items()) n += i.item.type == type;
    for (const auto& p : d.hero.backpack) n += p.item.type == type;
    return n;
}

int in_memory(const game::HeroInventory& inv, const game::SharedChest& chest, uint32_t type) {
    int n = 0;
    for (const auto& kv : inv.items()) n += kv.second.type == type;
    for (const game::ChestItem& i : chest.items()) n += i.item.type == type;
    return n;
}

// Held mit dem Gegenstand im Rucksack und die Platte im Stand davor (Held gespeichert, Truhe ohne den Gegenstand).
void start_deposit(game::HeroInventory& inv, game::SharedChest& chest, Disk& d, uint32_t* id) {
    inv.add_item(thing(5171));
    *id = inv.add_item(thing(kTarget, 1, 2));
    d.chest = chest.encode();
    d.hero = inv.snapshot();
}

// Gegenstand in der Truhe und gespeichert, der Held ohne ihn.
void start_withdraw(game::HeroInventory& inv, game::SharedChest& chest, Disk& d, uint32_t* serial) {
    inv.add_item(thing(5171));
    d.hero = inv.snapshot();
    *serial = chest.add(thing(kTarget, 1, 2));
    d.chest = chest.encode();
}

// Ein Lauf mit Abbruch vor (after = false) oder nach dem Schreibvorgang crash (0: kein Abbruch).
struct Outcome {
    int on_disk = 0;    // wie oft der Gegenstand auf der Platte steht
    int in_memory = 0;  // wie oft im Speicher (Rucksack und Truhe zusammen)
    bool crashed = false;
    bool ok = false;  // der Vorgang meldet Ok
};

Outcome run_deposit(int crash, bool after) {
    game::HeroInventory inv(1);
    game::SharedChest chest;
    Disk d;
    uint32_t id = 0;
    start_deposit(inv, chest, d, &id);
    d.crash_at = crash;
    d.after = after;
    Outcome o;
    try {
        o.ok = game::chest_deposit(inv, chest, id, io_for(d, inv)) == game::ChestMove::Ok;
    } catch (const Crash&) {
        o.crashed = true;
    }
    o.on_disk = on_disk(d, kTarget);
    o.in_memory = in_memory(inv, chest, kTarget);
    return o;
}

Outcome run_withdraw(int crash, bool after) {
    game::HeroInventory inv(1);
    game::SharedChest chest;
    Disk d;
    uint32_t serial = 0;
    start_withdraw(inv, chest, d, &serial);
    d.crash_at = crash;
    d.after = after;
    Outcome o;
    try {
        o.ok = game::chest_withdraw(inv, chest, serial, io_for(d, inv)) == game::ChestMove::Ok;
    } catch (const Crash&) {
        o.crashed = true;
    }
    o.on_disk = on_disk(d, kTarget);
    o.in_memory = in_memory(inv, chest, kTarget);
    return o;
}

std::string abort_name(const char* what, int crash, bool after) {
    return std::string(what) + " (Abbruch " + std::to_string(crash) + (after ? " nach" : " vor") + ")";
}

}  // namespace

SACRED_TEST(shared_chest_deposit_abort_each_step) {
    // Schreibvorgang 1 ist die Truhe, 2 der Spielstand. Abbruch davor oder danach, dazu kein Abbruch.
    for (int crash = 0; crash <= 2; ++crash)
        for (const bool after : {false, true}) {
            const Outcome o = run_deposit(crash, after);
            check(o.on_disk >= 1 && o.on_disk <= 2,
                  abort_name("deposit: einmal oder zweimal auf der Platte, nie verloren", crash, after));
            if (!o.crashed)
                check(o.ok && o.on_disk == 1 && o.in_memory == 1, "ohne Abbruch genau einmal, in der Truhe");
            if (crash == 1 && !after) check(o.on_disk == 1, "vor dem ersten Schreiben: noch beim Helden");
            if (crash == 1 && after) check(o.on_disk == 2, "nach dem Schreiben der Truhe vor dem Spielstand: doppelt");
            if (crash == 2) check(o.on_disk == (after ? 1 : 2), "Spielstand: davor doppelt, danach einmal");
        }
}

SACRED_TEST(shared_chest_withdraw_abort_each_step) {
    // Schreibvorgang 1 ist der Spielstand, 2 die Truhe.
    for (int crash = 0; crash <= 2; ++crash)
        for (const bool after : {false, true}) {
            const Outcome o = run_withdraw(crash, after);
            check(o.on_disk >= 1 && o.on_disk <= 2,
                  abort_name("withdraw: einmal oder zweimal auf der Platte, nie verloren", crash, after));
            if (!o.crashed) check(o.ok && o.on_disk == 1 && o.in_memory == 1, "ohne Abbruch genau einmal, beim Helden");
            if (crash == 1 && !after) check(o.on_disk == 1, "vor dem Spielstand: noch in der Truhe");
            if (crash == 1 && after) check(o.on_disk == 2, "Spielstand geschrieben, Truhe noch nicht: doppelt");
            if (crash == 2) check(o.on_disk == (after ? 1 : 2), "Truhe: davor doppelt, danach einmal");
        }
}

SACRED_TEST(shared_chest_failed_writes) {
    game::HeroInventory inv(1);
    game::SharedChest chest;
    Disk d;
    uint32_t id = 0;
    start_deposit(inv, chest, d, &id);
    d.fail_chest = true;
    check(game::chest_deposit(inv, chest, id, io_for(d, inv)) == game::ChestMove::ChestNotWritten && inv.item(id) &&
              chest.items().empty(),
          "Einlegen, Truhe nicht geschrieben: alles beim Alten");
    d.fail_chest = false;
    d.fail_hero = true;
    check(game::chest_deposit(inv, chest, id, io_for(d, inv)) == game::ChestMove::HeroNotSaved && !inv.item(id) &&
              chest.items().size() == 1 && on_disk(d, kTarget) == 2,
          "Einlegen, Spielstand nicht geschrieben: in der Truhe, auf der Platte doppelt");
    d.fail_hero = false;
    const uint32_t serial = chest.items()[0].serial;

    d.fail_hero = true;
    check(game::chest_withdraw(inv, chest, serial, io_for(d, inv)) == game::ChestMove::HeroNotSaved &&
              chest.find(serial) && in_memory(inv, chest, kTarget) == 1,
          "Entnehmen, Spielstand nicht geschrieben: zurückgelegt, in der Truhe geblieben");
    d.fail_hero = false;
    d.fail_chest = true;
    check(game::chest_withdraw(inv, chest, serial, io_for(d, inv)) == game::ChestMove::ChestNotWritten &&
              chest.dirty() && !chest.find(serial) && on_disk(d, kTarget) == 2,
          "Entnehmen, Truhe nicht geschrieben: beim Helden, Platte doppelt, Truhe dirty");
    d.fail_chest = false;
    inv.add_item(thing(9));
    check(game::chest_deposit(inv, chest, inv.items().rbegin()->first, io_for(d, inv)) == game::ChestMove::Ok &&
              on_disk(d, kTarget) == 1,
          "der nächste Vorgang schreibt die Truhe mit: wieder einmal");
}

SACRED_TEST(shared_chest_move_rules) {
    game::HeroInventory inv(1);
    game::SharedChest chest;
    Disk d;
    uint32_t id = 0;
    start_deposit(inv, chest, d, &id);
    const game::ChestIo io = io_for(d, inv);
    check(game::chest_deposit(inv, chest, 9999, io) == game::ChestMove::NotFound &&
              game::chest_withdraw(inv, chest, 9999, io) == game::ChestMove::NotFound,
          "unbekannte Kennung und Seriennummer");
    // Am Zeiger geht es auch.
    check(inv.pick_up(id) == game::InventoryResult::Ok &&
              game::chest_deposit(inv, chest, id, io) == game::ChestMove::Ok && inv.held() == 0 &&
              chest.items().size() == 1,
          "Gegenstand am Zeiger einlegen");
    // Entnommen bekommt der Held eine neue Kennung, die Truhe zählt weiter.
    const uint32_t serial = chest.items()[0].serial;
    check(game::chest_withdraw(inv, chest, serial, io) == game::ChestMove::Ok && chest.items().empty() &&
              !inv.items().empty(),
          "wieder entnommen");
    uint32_t back = 0;
    for (const auto& kv : inv.items())
        if (kv.second.type == kTarget) back = kv.first;
    check(back != 0 && back != id, "neue Kennung beim Helden (die alte gehörte dem Rucksack davor)");
    check(game::chest_deposit(inv, chest, back, io) == game::ChestMove::Ok && chest.items()[0].serial == serial + 1,
          "zweites Einlegen: nächste Seriennummer");

    // Rucksack voll: Entnehmen ohne Platz ändert nichts. Truhe voll: Einlegen ohne Platz auch nicht.
    game::HeroInventory full(1);
    while (full.add_item(thing(7))) {
    }
    const uint32_t before = full.revision();
    check(game::chest_withdraw(full, chest, chest.items()[0].serial, io) == game::ChestMove::NoRoom &&
              chest.items().size() == 1 && full.revision() == before,
          "Rucksack voll: kein Platz, nichts geändert");
    game::SharedChest packed;
    while (packed.add(thing(8))) {
    }
    game::HeroInventory hero(1);
    const uint32_t one = hero.add_item(thing(kTarget));
    check(game::chest_deposit(hero, packed, one, io) == game::ChestMove::NoRoom && hero.item(one),
          "Truhe voll: kein Platz, der Gegenstand bleibt");
}
