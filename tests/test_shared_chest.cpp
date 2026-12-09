// Gemeinsame Truhe (Karte 3349): Format der Datei, beschädigte Dateien, Seriennummern, Geltung. Das Verschieben
// zwischen Rucksack und Truhe prüft test_shared_chest_move.cpp.
#include <windows.h>

#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "game/shared_chest.h"

using namespace sacred;
using sacred::test::check;

namespace {

game::InventoryItem thing(uint32_t type, int w, int h) {
    game::InventoryItem it;
    it.type = type;
    it.category = 2;
    it.weapon_kind = 1;
    it.size.width = uint8_t(w);
    it.size.height = uint8_t(h);
    it.values.type = type;
    it.values.price = 100 + type;
    it.values.damage_max[0] = uint16_t(type % 500);
    it.values.bonus_value[1] = int16_t(-3);
    it.name_key = type % 2 ? 0x800000C8u : 0;
    return it;
}

// Ordner für eine Datei der Truhe, leer (jeder Fall muss zweimal laufen können).
std::string chest_file(const char* name) {
    char tmp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, tmp);
    const std::string dir = path_join(std::string(tmp), "sacred_shared_chest_test");
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string path = path_join(dir, name);
    DeleteFileA(path.c_str());
    DeleteFileA((path + ".defekt").c_str());
    DeleteFileA((path + ".tmp").c_str());
    return path;
}

bool same_items(const game::SharedChest& a, const game::SharedChest& b) {
    if (a.items().size() != b.items().size() || a.next_serial() != b.next_serial()) return false;
    for (size_t i = 0; i < a.items().size(); ++i) {
        const game::ChestItem &x = a.items()[i], &y = b.items()[i];
        if (x.serial != y.serial || x.x != y.x || x.y != y.y || x.item.type != y.item.type ||
            x.item.size.width != y.item.size.width || x.item.name_key != y.item.name_key ||
            x.item.values.price != y.item.values.price || x.item.socketed.size() != y.item.socketed.size())
            return false;
    }
    return true;
}

game::SharedChest filled() {
    game::SharedChest c;
    c.add(thing(1712, 1, 3));
    c.add(thing(5171, 1, 1));
    game::InventoryItem socketed = thing(2147, 2, 3);
    socketed.socketed.push_back(thing(4864, 1, 1).values);
    socketed.socketed.push_back(thing(4865, 1, 1).values);
    c.add(socketed);
    return c;
}

}  // namespace

SACRED_TEST(shared_chest_format_roundtrip) {
    game::SharedChest a = filled();
    const std::vector<uint8_t> bytes = a.encode();
    check(bytes.size() > 100 && bytes[0] == 'R' && bytes[1] == 'S' && bytes[2] == 'C' && bytes[3] == 'H',
          "Kennung RSCH am Anfang");
    game::SharedChest b;
    std::string err;
    check(b.decode(ByteView(bytes.data(), bytes.size()), &err) && same_items(a, b) && !b.dirty(),
          "Lesen gibt dieselben Gegenstände, Zellen und Seriennummern");
    check(b.items()[2].item.socketed.size() == 2 && b.items()[2].item.size.height == 3,
          "gesockelte Gegenstände und Größe bleiben");
    check(a.items()[0].serial == 1 && a.items()[1].serial == 2 && a.items()[2].serial == 3 && a.next_serial() == 4,
          "Seriennummern ab 1 aufsteigend");
    const game::ChestItem* wide = a.find(3);
    check(wide && a.at_cell(wide->x + 1, wide->y + 2) == 3, "ein 2 x 3 Gegenstand belegt alle sechs Zellen");

    // Nummern werden nie wiederverwendet, auch nicht nach Entnehmen und Schreiben.
    game::InventoryItem got;
    check(a.take(2, &got) && got.type == 5171 && !a.find(2), "Gegenstand 2 entnommen");
    check(a.add(thing(777, 1, 1)) == 4, "der nächste bekommt 4, nicht die freie 2");
    check(!a.take(2) && a.take(1) && a.take(3) && a.take(4) && a.items().empty(), "alles herausnehmen");
    check(a.add(thing(1, 1, 1)) == 5, "auch leer zählt die Nummer weiter");
}

SACRED_TEST(shared_chest_file_roundtrip) {
    const std::string path = chest_file("roundtrip.rsc");
    game::SharedChest none;
    std::string err;
    check(none.load(path, &err) && none.items().empty() && !file_exists(path),
          "ohne Datei: leere Truhe, nichts angelegt");
    game::SharedChest a = filled();
    check(a.dirty() && a.save(path) && !a.dirty() && file_exists(path) && !file_exists(path + ".tmp"),
          "geschrieben, keine Hilfsdatei bleibt");
    game::SharedChest b;
    check(b.load(path, &err) && same_items(a, b), "Lesen der Datei gibt dasselbe");
    check(!a.save(path_join(path_join(path, "kein"), "ordner.rsc")) && a.add(thing(9, 1, 1)) != 0 && a.dirty(),
          "Schreiben ins Nichts scheitert, die Truhe bleibt dirty");
    check(game::shared_chest_path("C:\\a\\b\\sacred.ini") == "C:\\a\\b\\shared_chest.rsc" &&
              game::shared_chest_path("sacred.ini") == "shared_chest.rsc",
          "Pfad neben der sacred.ini");
}

SACRED_TEST(shared_chest_damaged) {
    const game::SharedChest a = filled();
    const std::vector<uint8_t> bytes = a.encode();
    game::SharedChest probe;
    std::string err;
    int accepted = 0;
    for (size_t n = 0; n < bytes.size(); ++n)
        if (probe.decode(ByteView(bytes.data(), n), &err)) ++accepted;
    check(accepted == 0, "keine abgeschnittene Fassung wird angenommen");
    std::vector<uint8_t> flipped = bytes;
    flipped[bytes.size() / 2] ^= 0x10;
    check(!probe.decode(ByteView(flipped.data(), flipped.size()), &err) && err.find("Prüfsumme") != std::string::npos,
          "ein gekipptes Bit: Prüfsumme");
    std::vector<uint8_t> grown = bytes;
    grown.push_back(0);
    check(!probe.decode(ByteView(grown.data(), grown.size()), &err), "ein Byte zu viel wird nicht angenommen");

    // Beschädigte Datei: wird zur Seite gelegt, nie überschrieben.
    const std::string path = chest_file("damaged.rsc");
    const std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + 60);
    write_file(path, cut);
    game::SharedChest b = filled();
    check(!b.load(path, &err) && !err.empty() && b.items().empty() && !file_exists(path) &&
              file_exists(path + ".defekt") && read_file(path + ".defekt") == cut,
          "beschädigte Datei: leere Truhe, Datei als .defekt gesichert, Meldung");
    check(b.add(thing(3, 1, 1)) && b.save(path) && file_exists(path + ".defekt"),
          "danach schreibt die Truhe neu, .defekt bleibt");
}

SACRED_TEST(shared_chest_full_and_gate) {
    game::SharedChest c;
    uint32_t added = 0;
    for (int i = 0; i < game::kChestWidth * game::kChestHeight; ++i)
        added += c.add(thing(10 + uint32_t(i), 1, 1)) ? 1 : 0;
    check(added == uint32_t(game::kChestWidth * game::kChestHeight) && !c.has_room(thing(1, 1, 1)) &&
              c.add(thing(1, 1, 1)) == 0,
          "Raster 20 x 8 voll: kein Platz, add gibt 0");
    check(c.take(c.at_cell(3, 4)) && c.has_room(thing(1, 1, 1)) && !c.has_room(thing(1, 1, 2)),
          "eine freie Zelle nimmt 1 x 1, nicht 1 x 2");

    constexpr bool kOn = true, kOff = false;
    game::ChestGate g;
    check(game::shared_chest_active(kOn, g) && !game::shared_chest_active(kOff, g), "Einstellung entscheidet");
    g.original_mode = true;
    check(!game::shared_chest_active(kOn, g), "Original-Modus: nie");
    g = game::ChestGate();
    g.autopilot = true;
    check(!game::shared_chest_active(kOn, g), "Autopilot: nie");
    g = game::ChestGate();
    g.multiplayer_guest = true;
    check(!game::shared_chest_active(kOn, g), "Gast im Mehrspieler: nie");
}
