// Schmied (docs/module-smith.md): Preise und Anteile gegen die Werte der Exe, Füllen und Leeren, der Schmied aus den
// Skripten, Arbeit an der Klinge der Seraphim, Fensterablauf ohne Fenster und der Spielstand. Mit
// SACRED_SMITH_SHOTS=<Ordner> zeichnet smith_window_picture zusätzlich das Fenster und legt es dort ab.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/session.h"
#include "game/smith.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/item_pictures.h"
#include "hud/smith_window.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "rules/smith.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

// Der Schmied an der Straße (Sektor 50,44) und die Klinge der Seraphim (Typ 7901).
constexpr int kSmithX = 3253, kSmithY = 2867;
constexpr uint32_t kBlade = 7901;

std::string num(long long v) {
    return std::to_string(v);
}

struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Play(const std::string& game_dir, uint32_t cls = 1) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = cls;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        close_windows();
    }
    void close_windows() {
        for (int i = 0; i < 16 && in->window_open(); ++i) in->choose(0);
    }
    void run(int frames) {
        for (int i = 0; i < frames; ++i) {
            if (!in->paused()) s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
        }
    }
    uint32_t visit_smith() {
        s->game().place_hero(game::CellPos{kSmithX + 2, kSmithY + 2, 0});
        run(120);
        close_windows();
        uint32_t best = 0;
        double best_d = 0;
        const game::Hero& h = s->game().hero();
        for (const game::Creature& c : s->population().creatures()) {
            const double d = std::hypot(c.x - h.x, c.y - h.y);
            if (in->is_smith(c) && (!best || d < best_d)) {
                best = c.id;
                best_d = d;
            }
        }
        return best;
    }
    // Die Klinge vom Gürtel an den Zeiger. Die eines neuen Spiels hat keinen Sockel: sie bekommt hier einen.
    uint32_t take_blade() {
        game::HeroInventory& inv = s->character().inventory();
        uint32_t id = inv.equipped(rules::kRightHand);
        game::InventoryItem it;
        if (id && !rules::socket_count(inv.item(id)->values) && inv.remove(id, &it)) {
            it.values.sockets[0] = 1;
            id = inv.add_equipped(std::move(it), rules::kRightHand);
        }
        if (!id || inv.pick_up(id) != game::InventoryResult::Ok) return 0;
        return id;
    }
};

ItemValues plain_item() {
    ItemValues v;
    v.type = 1;
    v.sockets[0] = 3;  // Gold
    v.sockets[1] = 1;  // Bronze
    v.level = 10;
    v.required_level = 6;
    v.required[0] = 20;
    v.damage_min[0] = 50;
    v.damage_max[0] = 60;
    v.attack = 10;
    return v;
}

}  // namespace

SACRED_TEST(smith_price_and_shares) {
    // 0x6A2B20 bei 53 Bit: ein Gegenstand im Wert 1000 mit einem Sockel kostet 549, nicht 550.
    check(rules::smith_price(1000, 0, 1, 1.0f) == 549, "Wert 1000, ein Sockel: 549");
    check(rules::smith_price(1000, 0, 0, 1.0f) == 549, "ohne Sockel zählt einer");
    const uint32_t two = rules::smith_price(1000, 2000, 2, 1.0f);
    check(two == 1499 || two == 1500, "Rune (2000) und zwei Sockel (" + num(two) + ")");
    check(rules::socket_share(100, 3, 2) == 110, "A 100 in Gold bei Stufe 2 bringt 110, nicht 111");
    check(rules::socket_share(100, 1, 0) == 100 && rules::socket_share(200, 2, 5) == 215, "Bronze und Silber");
    check(
        rules::smith_tier(rules::Difficulty::Bronze, 688) == 0 && rules::smith_tier(rules::Difficulty::Gold, 367) == 3,
        "Stufe der Kreatur: Schwierigkeit, Neophystis eins mehr");
    check(rules::dwarf_tier(0) == 0 && rules::dwarf_tier(20) == 1 && rules::dwarf_tier(60) == 2 &&
              rules::dwarf_tier(180) == 5 && rules::dwarf_tier(250) == 5,
          "Stufen des Zwergs");
    check(std::fabs(rules::dwarf_price_factor(21) - 1.0f) < 1e-6f && rules::dwarf_price_factor(121) == 0.5f,
          "Preisfaktor des Zwergs");
    check(rules::dwarf_allows(3, 1, 8) && !rules::dwarf_allows(4, 1, 8), "Stufengrenze des Zwergs");
    check(rules::upgrade_type(0, 0, false) == 8000 && rules::upgrade_type(1, 3, false) == 8023 &&
              rules::upgrade_type(2, 5, false) == 8035 && rules::upgrade_type(2, 1, true) == 8043,
          "Typen der Upgrades");
    check(rules::socketable(1, rules::cat::Ring) && rules::socketable(1, rules::cat::Rune) &&
              rules::socketable(6089, 0) && !rules::socketable(1, rules::cat::Weapon),
          "was in einen Sockel darf");
}

SACRED_TEST(smith_fill_and_empty) {
    ItemValues item = plain_item();
    const ItemValues before = item;
    std::vector<ItemValues> parts;
    ItemValues ring;
    ring.type = 2;
    ring.attack = 100;
    ring.damage_max[0] = 7;
    ring.skill = 4;
    ring.skill_level = 9;
    check(rules::fill_socket(item, parts, ring, 2, 20), "erster Sockel");
    check(item.attack == 10 + 110 && item.damage_max[0] == 60 + 7 && parts.size() == 1 && parts[0].smith_level == 2,
          "Gold bei Stufe 2: Anteile addiert, Stufe des Schmieds gemerkt");
    check(item.level == 20 && item.required_level == rules::required_level_for(20) && item.required[0] == 0 &&
              item.skill == 4 && item.skill_level == 9,
          "Stufe und Anforderungen wie nach 0x5D3AB0");
    check(item.legacy[0] == 6 && item.legacy[1] == 20, "alte Anforderungen in +0x7A gemerkt");
    check(rules::fill_socket(item, parts, ring, 0, 1) && item.attack == 120 + 100,
          "zweiter Sockel: Bronze, 101 knapp verfehlt");
    check(!rules::fill_socket(item, parts, ring, 0, 1), "dritter Sockel: keiner mehr frei");
    const ItemValues back = rules::empty_sockets(item, parts, 0);
    check(back.type == 2 && back.smith_level == 0 && parts.empty(), "Teil des gedrückten Sockels zurück");
    check(item.attack == before.attack && item.damage_max[0] == before.damage_max[0] &&
              item.required_level == before.required_level && item.required[0] == before.required[0] &&
              item.skill == 0 && item.skill_level == 0,
          "Werte und Anforderungen wie vorher");
    check(item.level == int(double(6 + 9) / double(0.8f) - 8.5), "Stufe aus der verlangten zurück");
    const ItemValues bonus = rules::bonuses_only(ring);
    check(bonus.attack == 0 && bonus.damage_max[0] == 0, "Träger zählt nur die Bonusplätze");
}

SACRED_TEST_DATA(smith_upgrades_in_tables) {
    Play p(game_dir);
    const GameData& gd = p.s->data();
    int ok = 0;
    for (int button = 0; button < 3; ++button)
        for (int tier = 0; tier < 6; ++tier)
            for (bool dwarf : {false, true}) {
                const uint32_t t = rules::upgrade_type(button, tier, dwarf);
                const game::InventoryItem it = game::make_inventory_item(gd, t);
                if (gd.weapons.find(t) && it.category == rules::cat::Upgrade) ++ok;
            }
    check(ok == 36, "alle Upgrades stehen in Weapon.pak mit Kategorie 26 (" + num(ok) + " von 36)");
    // Typen mit Sockeln schon in Weapon.pak, zum Ausprobieren mit -wear.
    std::string worn;
    int shown = 0;
    for (const WeaponRecord& w : gd.weapons.records()) {
        const game::InventoryItem it = game::make_inventory_item(gd, w.id());
        if (shown < 8 && rules::smith_takes(it.category, w.values) &&
            game::HeroInventory::may_use(it, p.s->character().requirements()) == game::InventoryResult::Ok) {
            worn += " " + num(w.id()) + "(Kat " + num(it.category) + ", " + num(rules::socket_count(w.values)) + ")";
            ++shown;
        }
    }
    std::printf("     mit Sockeln, für die Seraphim auf Stufe 1:%s\n", worn.c_str());
    const ItemValues& v = gd.weapons.find(8000)->values;
    std::printf("     8000: Preis %u, A %d, D %d, Stufe %d, Bonus %u\n", v.price, v.attack, v.defense, v.level,
                v.bonus_effect[0] & 0xFFFF);
    check(!gd.texts.text_by_name("UI_BLACKSMITH_MAKE").empty() && !gd.texts.text_by_number(0x26DC).empty() &&
              !gd.texts.text_by_number(0x26DD).empty() && !gd.texts.text_by_number(0x26D8).empty() &&
              !gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN").empty() &&
              !gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN_ITEM").empty(),
          "Texte des Fensters in global.res");
}

SACRED_TEST_DATA(smith_work_on_blade) {
    Play p(game_dir);
    const uint32_t id = p.visit_smith();
    check(id != 0, "der Schmied steht in der Welt");
    if (!id) return;
    check(p.in->click_creature(id), "Klick auf den Schmied");
    for (int i = 0; i < 900 && !p.in->smithing(); ++i) {
        p.close_windows();
        p.run(1);
    }
    check(p.in->smithing() && !p.in->trading() && p.in->smith().bench.tier == 0,
          "Inventar und Schmiedefenster, Stufe 0 auf Bronze");
    game::HeroCharacter& hero = p.s->character();
    game::HeroInventory& inv = hero.inventory();
    game::SmithBench& b = p.in->smith().bench;

    const uint32_t blade = p.take_blade();
    check(blade && inv.held_item()->type == kBlade, "Klinge am Zeiger");
    check(game::smith_press_grid(hero, b, 1, 1).done && b.work && b.work->type == kBlade && !inv.held(),
          "die Klinge geht ins Raster");
    check(b.sockets() >= 1 && b.filled() == 0, "sie hat einen Sockel (" + num(b.sockets()) + ")");
    const ItemValues before = b.work->values;
    check(game::smith_price(hero, b) > 0 && !game::smith_can_work(hero, b), "nichts wartet: kein Schmieden");

    check(game::smith_press_button(hero, b, 0) && b.upgrade == 8000, "Knopf Schleifen: Upgrade 8000 am Zeiger");
    check(!game::smith_press_grid(hero, b, 0, 0).done, "das Raster nimmt kein Upgrade");
    check(game::smith_press_socket(hero, b, 0).done && !b.upgrade && b.waiting[0] && b.waiting[0]->type == 8000,
          "Upgrade wartet im ersten Sockel");
    const uint32_t price = game::smith_price(hero, b);
    const uint32_t expect = rules::smith_price(before.price, b.waiting[0]->values.price, b.sockets(), 1.0f);
    std::printf("     Klinge: Wert %u, Sockel %d, Upgrade %u, Preis %u\n", before.price, b.sockets(),
                b.waiting[0]->values.price, price);
    check(price == expect && price >= 500, "Preis nach 0x6A2B20");
    inv.set_gold(price - 1);
    check(!game::smith_work(hero, b) && inv.gold() == price - 1 && b.filled() == 0, "zu wenig Gold: nichts");
    inv.set_gold(price + 7);
    check(game::smith_work(hero, b) && inv.gold() == 7 && b.filled() == 1 && !b.anything_waits(),
          "geschmiedet: Preis weg, Sockel gefüllt");
    const ItemValues& after = b.work->values;
    check(b.work->socketed.size() == 1 && b.work->socketed[0].type == 8000 &&
              (after.attack > before.attack || after.damage_max[0] > before.damage_max[0] ||
               after.defense > before.defense || b.work->socketed[0].bonus_effect[0] != 0),
          "die Klinge ist besser (A " + num(before.attack) + " -> " + num(after.attack) + ")");

    // Zurück in die Hand: die Werte des Helden zählen den Sockel.
    check(game::smith_press_grid(hero, b, 0, 0).done && !b.work && inv.held() && inv.held_item()->socketed.size() == 1,
          "Klinge mit gefülltem Sockel zurück an den Zeiger");
    check(inv.equip_held(rules::kRightHand, hero.requirements()) == game::InventoryResult::Ok, "wieder angelegt");
    hero.refresh();

    // Gefüllten Sockel leeren: ein Upgrade ist verloren, die Werte gehen zurück.
    p.take_blade();
    game::smith_press_grid(hero, b, 0, 0);
    check(game::smith_press_socket(hero, b, 0).done && b.filled() == 0 && !inv.held() && !b.upgrade,
          "Sockel geleert, das Upgrade ist fort");
    check(b.work->values.attack == before.attack && b.work->values.damage_max[0] == before.damage_max[0],
          "Werte wie vor dem Schmieden");

    // Ein Ring wartet und kommt beim Schließen zurück in den Rucksack, mit der Klinge.
    uint32_t ring_type = 0;
    for (const WeaponRecord& w : p.s->data().weapons.records())
        if (!ring_type && w.id() < p.s->data().items.size() && p.s->data().items[w.id()].category() == rules::cat::Ring)
            ring_type = w.id();
    const uint32_t ring = hero.give_item(ring_type);
    check(ring && inv.pick_up(ring) == game::InventoryResult::Ok, "Ring am Zeiger");
    check(game::smith_press_socket(hero, b, 0).done && b.waiting[0] && !inv.held(), "der Ring wartet");
    const size_t items = inv.items().size(), lying = p.in->ground_items().size();
    p.in->end_smith();
    check(!p.in->smithing() && inv.items().size() == items + 2 && p.in->ground_items().size() == lying,
          "Fenster zu: Klinge und Ring wieder im Rucksack (" + num(inv.items().size()) + " nach " + num(items) + ", " +
              num(p.in->ground_items().size()) + " nach " + num(lying) + " am Boden)");

    // Spielstand: die Klinge mit gefülltem Sockel übersteht Speichern und Laden.
    uint32_t in_bag = 0;
    for (const auto& kv : inv.items())
        if (kv.second.type == kBlade) in_bag = kv.first;
    check(inv.pick_up(in_bag) == game::InventoryResult::Ok, "Klinge aus dem Rucksack");
    check(p.in->talk_now(id) && p.in->smithing(), "noch einmal zum Schmied");
    game::SmithBench& b2 = p.in->smith().bench;
    game::smith_press_grid(hero, b2, 0, 0);
    game::smith_press_button(hero, b2, 1);
    game::smith_press_socket(hero, b2, 0);
    inv.set_gold(100000);
    check(game::smith_work(hero, b2), "Härten");
    p.in->end_smith();
    const std::vector<uint8_t> data = interact::save_game(*p.s, *p.in);
    Play q(game_dir);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(data.data(), data.size()), &error), "geladen: " + error);
    bool found = false;
    for (const auto& kv : q.s->character().inventory().items())
        if (kv.second.type == kBlade)
            found = kv.second.socketed.size() == 1 && kv.second.socketed[0].type == 8020 &&
                    kv.second.values.legacy[0] == before.required_level;
    check(found, "Sockel, Teil und gemerkte Anforderungen im Stand");
}

// Der Zwerg schmiedet selbst: Knopf mit der Fertigkeit 33.
SACRED_TEST_DATA(smith_dwarf_own) {
    Play p(game_dir, rules::kDwarf);
    game::HeroCharacter& hero = p.s->character();
    const int skill = game::smithing_skill(hero);
    std::printf("     Zwerg: Fertigkeit 33 auf %d\n", skill);
    check(p.in->open_own_smithy() == (skill > 0), "der Knopf braucht die Fertigkeit");
    if (skill > 0) check(p.in->smith().bench.dwarf && p.in->smith().creature == 0, "der Held ist der Schmied");
    Play s(game_dir);
    check(!s.in->open_own_smithy(), "die Seraphim hat den Knopf nicht");
}

// Der Fensterablauf, wie die Anwendung ihn fährt: SmithWindow vor Hud, ohne Renderer.
SACRED_TEST_DATA(smith_window_flow) {
    Play p(game_dir);
    const uint32_t id = p.visit_smith();
    check(id != 0, "Schmied");
    if (!id) return;
    game::HeroCharacter& hero = p.s->character();
    game::HeroInventory& inv = hero.inventory();
    FontCache fonts;
    Ui ui(fonts);
    static const int res[][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}};
    for (const auto& r : res) {
        const UiScale us = make_ui_scale(r[0], r[1]);
        const std::string at_res = " bei " + num(r[0]) + "x" + num(r[1]);
        hud::Hud h;
        hud::SmithWindow window;
        p.in->end_smith();
        p.in->talk_now(id);
        hud::SmithFrame last;
        auto step = [&](hud::HudInput in) {
            ui.begin(nullptr, us, UiInput());
            last = window.before_hud(ui, in, h, *p.in, hero);
            return h.frame(ui, in, hero, 720);
        };
        auto click = [&](const std::string& name, bool right = false) {
            hud::HudInput in;
            if (!hud::SmithWindow::target(name, us, in.mouse_x, in.mouse_y))
                hud::Hud::target(name, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
            (right ? in.right_pressed : in.left_pressed) = true;
            return step(in);
        };
        step(hud::HudInput{});
        check(window.is_open() && h.inventory_open() && last.sounds == std::vector<uint32_t>{7108},
              "Inventar und Schmiedefenster offen, Ton des Schmieds" + at_res);
        game::SmithBench& b = p.in->smith().bench;
        inv.set_gold(100000);
        check(p.take_blade() != 0, "Klinge am Zeiger" + at_res);
        click("smith:grid:1:2");
        check(b.work && !inv.held() && last.click_used, "ins Raster" + at_res);
        click("smith:button:2");
        check(window.holding_upgrade(*p.in) && b.upgrade == 8030, "Veredeln am Zeiger" + at_res);
        click("cell:0:0");
        check(b.upgrade == 8030 && !inv.held(), "der Rucksack nimmt es nicht" + at_res);
        click("smith:socket:0");
        check(b.waiting[0] && !b.upgrade, "wartet im Sockel" + at_res);
        click("smith:work", true);
        check(b.filled() == 1 && inv.gold() < 100000 && last.sounds == std::vector<uint32_t>({7100, 7108}),
              "rechte Taste auf dem Knopf schmiedet" + at_res);
        click("smith:socket:0");
        check(b.filled() == 0, "Sockel wieder leer" + at_res);
        hud::HudInput esc;
        esc.key_escape = true;
        step(esc);
        step(hud::HudInput{});
        check(!window.is_open() && !p.in->smithing() && !h.inventory_open(), "Esc schließt alles" + at_res);
        // Die Klinge wieder in die Hand für die nächste Auflösung.
        for (const auto& kv : inv.items())
            if (kv.second.type == kBlade && inv.place_of(kv.first) == game::ItemPlace::Backpack) {
                inv.equip_from_backpack(kv.first, hero.requirements());
                break;
            }
    }
}

SACRED_TEST_DATA(smith_window_picture) {
    const char* dir = std::getenv("SACRED_SMITH_SHOTS");
    if (!dir) return;
    Play p(game_dir);
    const uint32_t id = p.visit_smith();
    if (!id || !p.in->talk_now(id)) {
        check(false, "Schmied angesprochen");
        return;
    }
    game::HeroCharacter& hero = p.s->character();
    ModelPak models(p.vfs.require("PAK/models.pak"));
    TextureArchive tex(p.vfs.require("PAK/texture.pak"));
    TextureArchive extra(p.vfs.require("PAK/texture03.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&extra);
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(p.vfs, soft, tex);
    FontCache fonts;
    Ui ui(fonts);
    ui.set_images(&assets.images());
    hud::HudImages images;
    images.load(tex, soft);
    check(images.missing() == 0, "alle Bilder da");
    hud::ItemPictures pictures(models, lookup, p.s->data());
    const UiScale us = make_ui_scale(1024, 768);
    hud::Hud h;
    h.set_images(&images);
    h.set_pictures(&pictures);
    hud::SmithWindow window;
    window.set_images(&images);
    window.set_pictures(&pictures);
    auto step = [&](hud::HudInput in) {
        ui.begin(nullptr, us, UiInput());
        window.before_hud(ui, in, h, *p.in, hero);
        h.frame(ui, in, hero, 720);
    };
    step(hud::HudInput{});
    game::SmithBench& b = p.in->smith().bench;
    p.take_blade();
    game::smith_press_grid(hero, b, 1, 2);
    game::smith_press_button(hero, b, 0);
    game::smith_press_socket(hero, b, 0);
    hero.inventory().set_gold(100000);
    hud::HudInput hover;
    hud::SmithWindow::target("smith:work", us, hover.mouse_x, hover.mouse_y);
    step(hover);
    Image got;
    for (int frame = 0; frame < 8; ++frame) {
        soft.begin_frame(0xff202830u);
        ui.begin(&soft, us, UiInput());
        soft.set_filter(TextureFilter::Linear);
        window.draw(ui, *p.in, hero);
        h.draw(ui, hero, 720);
        window.draw_overlay(ui, h, *p.in, hero);
        soft.end_frame(&got);
    }
    write_file(std::string(dir) + "/schmied.png", encode_png(got));
    check(true, "Bild geschrieben");
}
