// Pferde (docs/module-horses.md): Preise und Reitprobe gegen die Werte der Exe, HorseData aus Balance.bin,
// Pferdehändler und Ställe aus den Skripten, Kaufen, Aufsitzen, Tempo, Zuschläge des Reiters, Spielstand.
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
#include "core/image.h"
#include "core/image_file.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/save_io.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "hud/horse_window.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_text.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "rules/horses.h"
#include "scene/actor_scene.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string num(long long v) {
    return std::to_string(v);
}

// Der Stall an der Straße östlich der Kapelle: Händler 3360,2513, sein Pferd (Typ 555, Klasse 1, Stufe 1) bei
// 3359,2515.
constexpr int kStableX = 3358, kStableY = 2516;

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
            s->update(1.0 / 60.0);  // ohne auf paused() zu achten: ein Skript der Kapelle hält die Zeit an
            in->update(1.0 / 60.0);
        }
    }
    void go(int cx, int cy) {
        s->game().place_hero(game::CellPos{cx, cy, 0});
        run(120);
        close_windows();
    }
    // Der Händler und das Pferd des Stalls (Kennungen aus den Skripten).
    uint32_t trader = 0, horse = 0;
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id && !c.gone) return &c;
        return nullptr;
    }
    void find_stable() {
        const game::Horses& hs = s->horses();
        for (const game::Creature& c : s->population().creatures()) {
            if (hs.is_trader(c) && c.cell_x() == 3360 && c.cell_y() == 2513) trader = c.id;
            if (hs.for_sale(c) && c.cell_x() == 3359 && c.cell_y() == 2515) horse = c.id;
        }
    }
};

BalanceTable load_balance(const std::string& game_dir) {
    Vfs vfs(game_dir, "");
    const std::vector<uint8_t> bal = read_file(vfs.require("bin/Balance.bin"));
    return BalanceTable::parse(ByteView(bal.data(), bal.size()));
}

}  // namespace

SACRED_TEST_DATA(horse_balance_data) {
    const BalanceTable t = load_balance(game_dir);
    // HorseData (Balance.bin, Tabelle 4) wie in der Tabelle von OpenSacred docs/re/horses.md.
    check(t.horses.size() == 9, "neun Klassen HorseData");
    const rules::HorseRow c1 = rules::horse_row(t, 1), c8 = rules::horse_row(t, 8), c9 = rules::horse_row(t, 9);
    check(c1.pace == 140 && c1.trample_most == 5 && c1.trample_damage == 25 && c1.health_a == 5 && c1.health_b == 15 &&
              c1.regeneration == 55 && c1.riding == 0,
          "Klasse 1: 140, 5, 25, 5, 15, 55, 0");
    check(c8.pace == 160 && c8.riding == 10 && c9.pace == 175 && c9.riding == 25,
          "Klassen 8 und 9 verlangen Reiten 10 und 25");
    check(rules::horse_row(t, 0).pace == 0 && rules::horse_row(t, 10).riding == 0, "ohne Zeile lauter 0");
    // Die Preiswerte je Klasse im Abbild: a = 1000 c, b = 100, c = 2 (0xAD4CC0, Zugriff 0x426920).
    bool prices = true;
    for (int cls = 1; cls <= 9; ++cls) {
        const uint32_t at = rules::bal::BasisPferd + 12u * uint32_t(cls - 1);
        prices = prices && t.f32(at) == 1000.0f * float(cls) && t.f32(at + 4) == 100.0f && t.f32(at + 8) == 2.0f;
    }
    check(prices, "BasisPferd: 1000 c, 100, 2 je Klasse");
    const rules::Balance b(t);
    check(
        b.i(rules::bal::ReitenSkOff) == 67 && b.i(rules::bal::ReitenSKLev) == 30 && b.i(rules::bal::ReitenSKMW) == 100,
        "Kurve der Reitfertigkeit 67, 30, 100");
    check(b.i(rules::bal::HorseOverrideTime) == 10 || b.f(rules::bal::HorseOverrideTime) == 10.0f,
          "HorseOverrideTime 10 (" + num(b.i(rules::bal::HorseOverrideTime)) + ", " +
              std::to_string(b.f(rules::bal::HorseOverrideTime)) + ")");
}

SACRED_TEST_DATA(horse_prices) {
    const BalanceTable t = load_balance(game_dir);
    // Grundpreis (0x426920): Klasse 1 kostet auf den Stufen 1 und 2 1.102 und auf 10 2.062.
    check(rules::horse_base_price(t, 1, 1) == 1102 && rules::horse_base_price(t, 1, 2) == 1102,
          "Klasse 1, Stufe 1 und 2: 1102");
    check(rules::horse_base_price(t, 1, 10) == 2062, "Klasse 1, Stufe 10: 2062");
    check(rules::horse_base_price(t, 3, 5) == 3000 + 4 * (100 + 8), "Klasse 3, Stufe 5: 3432");
    check(rules::horse_base_price(t, 0, 4) == (5 * 4 + 50) * 20 && rules::horse_base_price(t, 12, 4) == 1400,
          "andere Klassen: (5 L + 50) 20");
    // Verlangter Preis (Fenster 0x6BEB90): P - floor(0,005 s P), mindestens P / 2.
    check(rules::horse_asking_price(1102, 0) == 1102, "ohne Handel kein Nachlass");
    check(rules::horse_asking_price(1102, 21) == 987, "Handel 21: 1102 - 115 = 987");
    check(rules::horse_asking_price(1102, 100) == 552 && rules::horse_asking_price(1102, 150) == 551,
          "nie unter die Hälfte (die Rundung von 0,005 gibt bei 100 noch 552)");
    check(rules::horse_asking_price(1000, 0x100 + 21) == 896, "von der Fertigkeit zählt nur das untere Byte");
    check(rules::horse_sale_price(987) == 651, "Verkauf: 0,66 von 987 abgeschnitten");
    // Heilen: floor(floor(P / most) (most - Leben) 0,25), höchstens ein Viertel von P.
    check(rules::horse_heal_price(1000, 100, 40) == 150, "Heilen 60 von 100: 150");
    check(rules::horse_heal_price(1000, 100, 0) == 250, "Heilen ganz: ein Viertel");
    check(rules::horse_heal_price(1000, 100, 100) == 0 && rules::horse_heal_price(1000, 0, 0) == 0, "nichts zu heilen");
    check(rules::horse_heal_price(1000, 300, 0) == 225 && rules::horse_heal_price(1000, 300, 150) == 112,
          "Heilen: P / most ganzzahlig geteilt (3 mal 300 mal 0,25 = 225, nicht 250)");
}

SACRED_TEST_DATA(horse_riding_rules) {
    const BalanceTable t = load_balance(game_dir);
    const rules::Balance b(t);
    // Reitprobe (0x4267D0): der Zwerg nie, sonst w6 der Klasse gegen Fertigkeit 22.
    check(rules::horse_may_ride(t, rules::kSeraphim, 0, 1) && !rules::horse_may_ride(t, rules::kSeraphim, 9, 8) &&
              rules::horse_may_ride(t, rules::kSeraphim, 10, 8) && !rules::horse_may_ride(t, rules::kMage, 24, 9) &&
              rules::horse_may_ride(t, rules::kMage, 25, 9),
          "Klasse 8 braucht 10, Klasse 9 braucht 25");
    check(!rules::horse_may_ride(t, rules::kDwarf, 255, 1), "der Zwerg reitet nie");
    check(rules::horse_may_ride(t, rules::kGladiator, 0, 0) && rules::horse_may_ride(t, rules::kGladiator, 0, 12),
          "eine Klasse ohne Zeile braucht 0");
    // Angriff (0x57C549): 0,675 ohne die Fertigkeit, 1,005 bei 30, höchstens 1,335.
    check(std::fabs(rules::riding_attack_factor(b, 0) - 0.675f) < 1e-4f, "ohne Reiten 0,675");
    check(std::fabs(rules::riding_attack_factor(b, 30) - 1.005f) < 1e-4f, "Reiten 30: 1,005");
    const float most = rules::riding_attack_factor(b, 255);
    check(most > 1.2f && most < 1.335f, "Reiten 255 bleibt unter 1,335 (" + std::to_string(most) + ")");
    // Leben (0x5527F0): Anteil nach der Stufe des Pferdes gegen die des Reiters.
    const float even = rules::riding_health_factor(t, 1, 1, 1);
    check(std::fabs(even - 1.05f) < 1e-4f, "Klasse 1, Stufe 1 gegen 1: 1 + 0,01 * 5 = " + std::to_string(even));
    check(rules::riding_health_factor(t, 1, 1, 100) < even, "ein hoher Reiter bekommt weniger vom schwachen Pferd");
    check(rules::riding_max_health(t, 1000, 1, 1, 1) == 1050, "höchstes Leben 1000 wird 1050");
    // Tempo (0x4F75F0): Satz mal GameSpeed mal Tempo der Klasse.
    check(b.f(rules::bal::GameSpeed) == 1.25f && rules::horse_speed(b, 200, 1) == 349 &&
              rules::horse_speed(b, 200, 4) == 550,
          "Tempo = Satz mal GameSpeed mal w0 mal 0,01: 200 auf Klasse 1 (140) 349 (float wie die Exe, nicht 350), auf "
          "Klasse 4 (220) 550 (" +
              num(rules::horse_speed(b, 200, 1)) + ", " + num(rules::horse_speed(b, 200, 4)) + ", " +
              std::to_string(b.f(rules::bal::GameSpeed)) + ")");
    // Der Sattel legt den Faktor auf A und den Anteil auf das Leben.
    rules::CombatBlock k;
    k.level = 10;
    k.attack = 100;
    k.attack_factor = 1;
    k.max_health = 500;
    rules::RiderBonus off;
    rules::apply_rider(b, off, k);
    check(k.attack == 100 && k.max_health == 500, "ohne Pferd ändert sich nichts");
    rules::RiderBonus on;
    on.on = true;
    on.cls = 1;
    on.horse_level = 10;
    rules::apply_rider(b, on, k);
    check(std::fabs(k.attack - 67.5f) < 0.01f && k.max_health > 500, "im Sattel: A 67,5 ohne Reiten, mehr Leben");
}

SACRED_TEST_DATA(horse_stables) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const game::Horses& hs = s.horses();
    int traders = 0, horses = 0, for_sale = 0, owned = 0;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone) continue;
        if (hs.is_trader(c)) ++traders;
        if (!hs.is_horse(c)) continue;
        ++horses;
        const game::HorseInfo* i = hs.info(c.id);
        if (hs.for_sale(c)) {
            ++for_sale;
            if (c.id == 138)  // das Pferd bei der Kapelle: Klasse 1, Stufe 1, vom Händler 137
                check(hs.class_of(c) == 1 && hs.level_of(c) == 1 && i->trader == 137 &&
                          i->stamp == game::kStampStable && c.type == 555,
                      "das Pferd des Stalls bei 3359,2515: Typ 555, Klasse 1, Stufe 1, Marke 160.000");
        }
        if (i && i->owned) ++owned;
    }
    std::printf("     Pferdehändler %d, Pferde %d, feil %d, eigene %d, Ställe %zu\n", traders, horses, for_sale, owned,
                hs.stalls().size());
    check(traders >= 10 && for_sale >= 50 && owned == 0 && hs.own() == 0,
          "die Skripte stellen Pferdehändler und feile Pferde, keins gehört dem Helden");
}

// Kaufen beim Händler: Klick auf das Pferd im Stall, Fenster, Gold, Eigentum.
SACRED_TEST_DATA(horse_buy) {
    Play p(game_dir);
    p.go(kStableX, kStableY);
    p.find_stable();
    check(p.trader && p.horse, "Händler und Pferd des Stalls");
    if (!p.trader || !p.horse) return;
    game::Horses& hs = p.s->horses();
    game::HeroInventory& inv = p.s->character().inventory();
    check(
        p.in->talk_now(p.horse) && p.in->horse_window_open() && p.in->horse_window().state == game::HorseDeal::HorseBuy,
        "ein Klick auf das feile Pferd zeigt das Fenster zum Kaufen");
    const game::HorseQuote q = hs.quote(*p.creature(p.horse));
    check(q.cls == 1 && q.level == 1 && q.base == 1102 && q.asking == 1102 && q.riding_needed == 0,
          "Klasse 1, Stufe 1: 1102 (" + num(q.base) + ", " + num(q.asking) + ")");
    // Ohne Gold kein Kauf; das Fenster bleibt.
    inv.set_gold(1101);
    check(!p.in->horse_deal() && hs.own() == 0 && inv.gold() == 1101, "zu wenig Gold: kein Kauf");
    inv.set_gold(5000);
    check(p.in->horse_deal() && !p.in->horse_window_open(), "gekauft, das Fenster schließt");
    check(hs.own() == p.horse && inv.gold() == 5000 - 1102, "das Pferd gehört dem Helden, das Gold ist weg");
    const game::HorseInfo* i = hs.info(p.horse);
    check(i && i->owned && i->stamp == 0 && !hs.for_sale(*p.creature(p.horse)), "keine Marke mehr, nicht mehr feil");
    // Ein Klick auf das eigene Pferd zeigt kein Fenster mehr, er steigt auf.
    check(p.in->talk_now(p.horse) && hs.riding() && !p.in->horse_window_open(),
          "ein Klick auf das eigene Pferd: aufgesessen");
    // Das Pferd rückt in den Stall nach, sobald das gekaufte 500 vom Platz weg ist.
    p.s->game().stop();
    p.in->mount_horse_now(p.horse);  // steigt ab
    check(!hs.riding(), "abgestiegen");
    game::Creature* mine = p.creature(p.horse);
    size_t slot = 0;
    for (size_t k = 0; k < hs.stalls().size(); ++k)
        if (hs.stalls()[k].horse == p.horse) slot = k;
    const double px = hs.stalls()[slot].x, py = hs.stalls()[slot].y;
    mine->x += 600;
    p.run(130);
    check(!hs.stalls().empty() && hs.stalls()[slot].horse != p.horse, "der Stall stellt ein neues Pferd");
    const game::Creature* fresh = p.creature(hs.stalls()[slot].horse);
    check(fresh && hs.for_sale(*fresh) && std::hypot(fresh->x - px, fresh->y - py) < 200,
          "das neue Pferd steht am Platz und ist feil");
}

namespace {

// Kauft das Pferd des Stalls und steigt auf; liefert false, wenn etwas davon nicht ging.
bool buy_and_mount(Play& p) {
    p.go(kStableX, kStableY);
    p.find_stable();
    if (!p.trader || !p.horse) return false;
    p.s->character().inventory().set_gold(5000);
    return p.in->talk_now(p.horse) && p.in->horse_deal() && p.in->talk_now(p.horse) && p.s->horses().riding();
}

}  // namespace

// Im Sattel: Tempo des Pferdes, Angriff und Leben des Reiters, das Pferd folgt, ein tödlicher Schlag, Absteigen.
SACRED_TEST_DATA(horse_ride) {
    Play p(game_dir);
    p.go(kStableX, kStableY);
    game::Game& g = p.s->game();
    game::HeroCharacter& hero = p.s->character();
    game::Horses& hs = p.s->horses();
    const rules::Balance bal(p.s->data().balance);
    const double foot_run = g.config().run_speed, foot_walk = g.config().walk_speed;
    const float foot_attack = hero.block().attack;
    const int foot_health = hero.max_health();
    check(buy_and_mount(p), "gekauft und aufgesessen");
    if (!hs.riding()) return;
    const game::Creature* horse = hs.mounted();
    const game::ActorType& t = p.s->types().get(horse->type);
    const int run = rules::horse_speed(bal, t.speed_run, 1), walk = rules::horse_speed(bal, t.speed_walk, 1);
    std::printf("     Typ %d: Tempo laufen %d, gehen %d (zu Fuß %.0f, %.0f)\n", horse->type, run, walk, foot_run,
                foot_walk);
    check(g.config().run_speed == run && g.config().walk_speed == walk, "Tempo des Pferdes statt des Helden");
    check(std::fabs(g.config().clip_rate - double(bal.f(rules::bal::GameSpeed)) * 1.4) < 1e-6,
          "Takt des Pferdes: GameSpeed mal 1,4");
    // Reiten 0: A mal 0,675; das höchste Leben 5 vom Hundert mehr (Klasse 1, Stufe 1).
    check(std::fabs(hero.block().attack - foot_attack * 0.675f) < 0.01f * foot_attack,
          "A im Sattel mal 0,675 (" + std::to_string(hero.block().attack) + " statt " + std::to_string(foot_attack) +
              ")");
    check(hero.max_health() == rules::riding_max_health(p.s->data().balance, foot_health, 1, 1, hero.level()),
          "höchstes Leben " + num(hero.max_health()) + " statt " + num(foot_health));
    // Das Pferd bleibt unter dem Reiter.
    g.walk_to_cell(game::CellPos{kStableX - 6, kStableY, 0});
    p.run(40);
    const game::Creature* h2 = hs.mounted();
    check(h2 && std::hypot(h2->x - g.hero().x, h2->y - g.hero().y) < 1.0 && g.hero().distance > 50,
          "das Pferd läuft mit dem Reiter");
    // Kunst im Sattel: Bit 1 nie, Bit 2 nur mit Bogen.
    check(rules::art_on_horseback(0, false) && !rules::art_on_horseback(1, true) &&
              !rules::art_on_horseback(2, false) && rules::art_on_horseback(2, true) &&
              !rules::art_on_horseback(3, true),
          "Flagbyte der Künste im Sattel");
    // Ein tödlicher Schlag: der Reiter behält 1 Leben, das Pferd fällt, der Held steht auf dem Boden.
    const int health = hero.health();
    int damage = health + 40;
    check(hs.absorb_lethal(damage, health) && damage == health - 1 && !hs.riding(),
          "tödlicher Schlag: 1 Leben bleibt, abgestiegen");
    p.run(5);
    const game::CreatureFight* f = p.s->combat().fight(p.horse);
    check(f && f->health <= 0 && hs.own() == 0, "das Pferd ist tot und gehört dem Helden nicht mehr");
    check(g.config().run_speed == foot_run && std::fabs(hero.block().attack - foot_attack) < 0.01f &&
              hero.max_health() == foot_health,
          "zu Fuß wie vorher: Tempo, A und Leben");
}

// Die Bewegungen des Reiters (165 bis 169, 193 bis 196, 234) in den Modellen der Heldenklassen.
SACRED_TEST_DATA(horse_rider_motions) {
    Play p(game_dir);
    ModelPak models(p.vfs.require("PAK/models.pak"));
    int sitting = 0, classes = 0;
    for (const uint32_t cls : {1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u}) {  // der Zwerg (8) hat keinen Platz: er reitet nie
        const game::HeroSetup setup = game::make_hero_setup(p.s->data(), cls, false);
        const int e = models.find(setup.model);
        if (e < 0) continue;
        ++classes;
        const MdlEntry& m = models.entry(uint32_t(e));
        std::string have;
        for (const int slot : {165, 166, 167, 168, 169, 193, 194, 195, 196, 234})
            if (m.slots[size_t(slot)]) have += " " + num(slot);
        std::printf("     Klasse %u (%s): Plätze%s\n", cls, setup.model.c_str(), have.c_str());
        if (cls == 8) {
            check(!m.slots[169] && !m.slots[166], "das Modell des Zwergs hat keine Reitbewegung, passend zu 0x4267D0");
            continue;
        }
        if (m.slots[169] || m.slots[166]) ++sitting;
    }
    check(classes == 8 && sitting == 7,
          "jedes Heldenmodell außer dem Zwerg sitzt (169 oder 166): " + num(sitting) + " von " + num(classes - 1));
}

// Der Reiter betritt keine Treppen, Teleporte und Eingänge (0x4F7E10): er bleibt davor stehen.
SACRED_TEST_DATA(horse_blocked_cells) {
    Play p(game_dir);
    game::Terrain& t = p.s->terrain();
    // Das Haus bei 3334,2530 hat eine Treppe; die Zellen mit Halbbyte 5 bis 9 sind für das Pferd gesperrt.
    int blocked = 0, walkable_blocked = 0;
    game::CellPos stairs{};
    for (int y = 2520; y < 2545; ++y)
        for (int x = 3325; x < 3345; ++x)
            if (t.mount_blocked(x, y, 0) && t.walkable(x, y, 0)) {
                ++walkable_blocked;
                if (!blocked) stairs = game::CellPos{x, y, 0};
                ++blocked;
            }
    check(blocked > 0 && walkable_blocked == blocked, "Zellen mit Halbbyte 3 und 5 bis 9 im Dorf: " + num(blocked));
    check(!t.mount_blocked(kStableX, kStableY, 0), "die Straße am Stall bleibt frei");
    if (!blocked) return;
    // Zu Fuß betritt der Held die Zelle, im Sattel nicht.
    p.go(stairs.x - 1, stairs.y);
    game::Game& g = p.s->game();
    check(g.walk_to_cell(stairs), "Weg zur Zelle");
    p.run(200);
    const bool foot_got_there = g.hero().cell_x() == stairs.x && g.hero().cell_y() == stairs.y;
    g.set_mounted(true);
    p.go(stairs.x - 1, stairs.y);
    g.walk_to_cell(stairs);
    p.run(200);
    check(foot_got_there && !(g.hero().cell_x() == stairs.x && g.hero().cell_y() == stairs.y),
          "zu Fuß auf der Zelle, im Sattel davor");
    g.set_mounted(false);
}

// Absteigen, Verkaufen und Heilen am Händler; ein totes Pferd bringt nichts.
SACRED_TEST_DATA(horse_sell_heal) {
    Play p(game_dir);
    check(buy_and_mount(p), "gekauft und aufgesessen");
    game::Horses& hs = p.s->horses();
    game::HeroInventory& inv = p.s->character().inventory();
    check(!p.in->talk_now(p.trader) && !p.in->horse_window_open(), "das Fenster gibt es nicht im Sattel");
    check(hs.dismount() && !hs.riding() && hs.own() == p.horse, "abgestiegen, das Pferd bleibt das eigene");
    const game::Creature* mine = p.creature(p.horse);
    const double d = std::hypot(mine->x - p.s->game().hero().x, mine->y - p.s->game().hero().y);
    check(d < 120, "das Pferd steht neben dem Held (" + num(int(d)) + ")");
    // Beim Händler: das Pferd ist nah, Zustand 1.
    check(p.in->talk_now(p.trader) && p.in->horse_window().state == game::HorseDeal::TraderSell,
          "auf dem Händler mit dem Pferd in der Nähe: Verkaufen und Heilen");
    p.in->end_horse();
    // Entfernt: Zustand 4.
    p.creature(p.horse)->x += 1300;
    check(p.in->talk_now(p.trader) && p.in->horse_window().state == game::HorseDeal::TooFar,
          "Pferd jenseits von 1000: Zustand 4");
    p.in->end_horse();
    p.creature(p.horse)->x -= 1300;
    // Verwundet: das Heilen kostet nach dem Preis; es heilt ganz.
    game::CreatureFight* f = p.s->combat().ensure(p.horse);
    f->health = f->block.max_health / 2;
    inv.set_gold(10000);
    check(p.in->talk_now(p.trader), "Fenster auf dem Händler");
    const game::HorseQuote q = hs.quote(*p.creature(p.horse));
    check(q.heal > 0 && q.heal <= q.asking / 4,
          "Heilpreis höchstens ein Viertel (" + num(q.heal) + " von " + num(q.asking) + ")");
    check(p.in->horse_heal() && inv.gold() == 10000 - q.heal && f->health == f->block.max_health, "geheilt, bezahlt");
    // Verkaufen: 0,66 des verlangten Preises, das Pferd gehört dem Händler.
    const uint32_t before = inv.gold();
    check(p.in->horse_deal() && hs.own() == 0 && inv.gold() == before + q.sale, "verkauft für " + num(q.sale));
    const game::HorseInfo* i = hs.info(p.horse);
    check(
        i && !i->owned && i->trader == p.trader && i->stamp == game::kStampStable && hs.for_sale(*p.creature(p.horse)),
        "das Pferd gehört dem Händler und ist wieder feil (Marke 160.000)");
    // Kein Pferd: Zustand 3.
    p.in->end_horse();
    check(p.in->talk_now(p.trader) && p.in->horse_window().state == game::HorseDeal::NoHorse, "ohne Pferd: Zustand 3");
}

// Ein Zwerg reitet nie (0x4267D0): Zustand 16 am Pferd und am Händler.
SACRED_TEST_DATA(horse_dwarf) {
    Play p(game_dir, rules::kDwarf);
    p.go(kStableX, kStableY);
    p.find_stable();
    check(p.trader && p.horse, "Stall");
    if (!p.horse) return;
    check(p.in->talk_now(p.horse) && p.in->horse_window().state == game::HorseDeal::Dwarf, "Pferd: Zustand 16");
    p.in->end_horse();
    check(p.in->talk_now(p.trader) && p.in->horse_window().state == game::HorseDeal::Dwarf, "Händler: Zustand 16");
    check(p.s->horses().can_mount(p.horse) == game::MountResult::Dwarf, "kein Aufsitzen");
}

// Der Fensterablauf, wie die Anwendung ihn fährt: HorseWindow vor Hud, ohne Renderer, bei drei Auflösungen.
SACRED_TEST_DATA(horse_window_flow) {
    Play p(game_dir);
    p.go(kStableX, kStableY);
    p.find_stable();
    check(p.trader && p.horse, "Händler und Pferd des Stalls");
    if (!p.trader || !p.horse) return;
    game::HeroInventory& inv = p.s->character().inventory();
    FontCache fonts;
    Ui ui(fonts);
    bool texts = true;
    for (const uint32_t n : {9066u, 9050u, 9051u, 9053u, 9061u, 9063u, 9067u, 9068u, 9069u, 9421u, 1070u, 1098u})
        texts = texts && !hud::res_text(p.s->data(), n).empty();
    check(texts && !p.s->data().texts.text_by_name("UI_DWARF_CANTRIDE").empty(),
          "alle Texte des Fensters stehen in global.res");
    static const int res[][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}};
    for (const auto& r : res) {
        const UiScale us = make_ui_scale(r[0], r[1]);
        const std::string at_res = " bei " + num(r[0]) + "x" + num(r[1]);
        hud::HorseWindow window;
        game::Horses& hs = p.s->horses();
        hud::HorseFrame last;
        auto step = [&](hud::HudInput in) {
            ui.begin(nullptr, us, UiInput());
            last = window.before_hud(ui, in, *p.in, *p.s);
        };
        auto click = [&](const std::string& name) {
            hud::HudInput in;
            hud::HorseWindow::target(name, us, in.mouse_x, in.mouse_y);
            in.left_pressed = true;
            step(in);
        };
        // Zu wenig Gold: der Knopf zum Kaufen fehlt, der Klick darauf tut nichts.
        inv.set_gold(100);
        p.in->end_horse();
        p.in->talk_now(p.horse);
        step(hud::HudInput{});
        check(window.is_open() && last.over_ui, "Fenster auf dem Pferd offen" + at_res);
        click("horse:deal");
        check(hs.own() == 0 && p.in->horse_window_open(), "ohne Gold kein Kauf, das Fenster bleibt" + at_res);
        // Genug Gold: Kauf, Ton der Münze, das Fenster schließt.
        inv.set_gold(3000);
        click("horse:deal");
        check(hs.own() == p.horse && !p.in->horse_window_open() && last.sounds == std::vector<uint32_t>{7100},
              "Kauf, Münzton, Fenster zu" + at_res);
        step(hud::HudInput{});
        check(!window.is_open(), "das Fenster ist zu" + at_res);
        // Auf dem Händler: Heilen und Verlassen; Esc schließt.
        p.in->talk_now(p.trader);
        step(hud::HudInput{});
        click("horse:leave");
        check(!p.in->horse_window_open(), "Verlassen schließt" + at_res);
        p.in->talk_now(p.trader);
        hud::HudInput esc;
        esc.key_escape = true;
        step(esc);
        check(!p.in->horse_window_open() && last.escape_used, "Esc schließt" + at_res);
        // Verkaufen für die nächste Auflösung.
        p.in->talk_now(p.trader);
        step(hud::HudInput{});
        click("horse:deal");
        check(hs.own() == 0, "verkauft" + at_res);
        // Das Pferd steht wieder im Stall des Händlers, feil für die nächste Runde.
        check(hs.for_sale(*p.creature(p.horse)), "wieder feil" + at_res);
    }
}

// Das Fenster als Bild: Kaufen, mit den Zeilen des Blatts. Mit SACRED_HORSE_SHOTS=<Ordner> liegt es dort.
SACRED_TEST_DATA(horse_window_picture) {
    const char* dir = std::getenv("SACRED_HORSE_SHOTS");
    if (!dir) return;
    Play p(game_dir);
    p.go(kStableX, kStableY);
    p.find_stable();
    p.s->character().inventory().set_gold(1500);
    if (!p.horse || !p.in->talk_now(p.horse)) {
        check(false, "Pferd angesprochen");
        return;
    }
    TextureArchive tex(p.vfs.require("PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(p.vfs, soft, tex);
    FontCache fonts;
    Ui ui(fonts);
    ui.set_images(&assets.images());
    hud::HudImages images;
    images.load(tex, soft);
    check(images.missing() == 0, "alle Bilder da");
    const UiScale us = make_ui_scale(1024, 768);
    hud::HorseWindow window;
    window.set_images(&images);
    hud::HudInput in;
    ui.begin(nullptr, us, UiInput());
    window.before_hud(ui, in, *p.in, *p.s);
    Image got;
    hud::HorseWindow::target("horse:deal", us, in.mouse_x, in.mouse_y);  // der Zeiger über dem Kauf: gelb
    ui.begin(nullptr, us, UiInput());
    window.before_hud(ui, in, *p.in, *p.s);
    for (int frame = 0; frame < 4; ++frame) {
        soft.begin_frame(0xff202830u);
        ui.begin(&soft, us, UiInput());
        soft.set_filter(TextureFilter::Linear);
        window.draw(ui, *p.in, *p.s);
        soft.end_frame(&got);
    }
    write_file(std::string(dir) + "/pferd-kaufen.png", encode_png(got));
    // Auf dem Händler mit dem eigenen, verwundeten Pferd: Heilen, Verkaufen, Verlassen.
    p.in->horse_deal();
    p.in->talk_now(p.horse);  // aufgesessen
    p.s->horses().dismount();
    game::CreatureFight* f = p.s->combat().ensure(p.horse);
    f->health = f->block.max_health / 3;
    p.in->talk_now(p.trader);
    ui.begin(nullptr, us, UiInput());
    window.before_hud(ui, in, *p.in, *p.s);
    for (int frame = 0; frame < 4; ++frame) {
        soft.begin_frame(0xff202830u);
        ui.begin(&soft, us, UiInput());
        soft.set_filter(TextureFilter::Linear);
        window.draw(ui, *p.in, *p.s);
        soft.end_frame(&got);
    }
    write_file(std::string(dir) + "/pferd-haendler.png", encode_png(got));
    check(true, "Bilder geschrieben");
}

// Held und Pferd gemeinsam gezeichnet: der Reiter sitzt auf dem Knochen "horse_bone" und spielt seine Bewegung.
// Mit SACRED_TEST_SHOTS=<Ordner> liegen die Bilder dort.
SACRED_TEST_DATA(horse_ride_picture) {
    Play p(game_dir);
    check(buy_and_mount(p), "gekauft und aufgesessen");
    game::Horses& hs = p.s->horses();
    if (!hs.riding()) return;
    ModelPak models(p.vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    WorldData world(p.vfs);
    SoftRenderer soft(400, 400);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureArchive extra(p.vfs.require("PAK/texture03.pak"));
    pages.add_archive(extra);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    lookup.add_archive(&extra);
    scene::ActorScene actors(*p.s, cache, lookup, pages);
    actors.draw_creatures = actors.draw_objects = false;
    game::View v;
    v.width = v.height = 400;
    v.zoom = 2;
    auto render = [&]() {
        const game::Hero& h = p.s->game().hero();
        v.cam_x = game::units_to_px_x(h.x, h.y);
        v.cam_y =
            game::units_to_px_y(h.x, h.y) - (p.s->game().hero_height() + 60.0) * game::kModelPixels * game::kViewCos;
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        Image img;
        soft.begin_frame(0xff506040u);
        pages.begin_frame();
        for (const scene::SceneObject& o : objs) o.draw(soft);
        soft.end_frame(&img);
        return img;
    };
    auto painted = [](const Image& a) {
        int n = 0;
        for (uint32_t px : a.pixels) n += px != 0xff506040u ? 1 : 0;
        return n;
    };
    const Image standing = render();
    check(painted(standing) > 2000 && !actors.hits().empty(),
          "Pferd und Reiter gezeichnet (" + num(painted(standing)) + " Pixel)");
    const scene::ActorHit hit = actors.hits().back();
    check(hit.kind == scene::ActorHit::Hero && hit.y1 - hit.y0 > 60 && hit.x1 - hit.x0 > 40,
          "die Trefferfläche umfasst beide: " + num(int(hit.x1 - hit.x0)) + " x " + num(int(hit.y1 - hit.y0)));
    // Laufen: das Pferd läuft, der Reiter sitzt weiter.
    p.s->game().walk_to_cell(game::CellPos{kStableX - 8, kStableY, 0});
    p.run(20);
    const Image running = render();
    int differing = 0;
    for (size_t i = 0; i < standing.pixels.size(); ++i) differing += standing.pixels[i] != running.pixels[i] ? 1 : 0;
    check(differing > 300, "im Lauf anderes Bild (" + num(differing) + " Pixel)");
    // Angriff im Sattel: ein Goblin neben dem Reiter, der Reiter schlägt mit der Bewegung 194.
    const game::Hero& hero = p.s->game().hero();
    game::Creature gob;
    gob.type = 76;
    gob.hostile = true;
    gob.flags = 1;
    gob.flags_set = true;
    gob.origin = game::Origin::Script;
    gob.x = gob.home_x = hero.x + 80;
    gob.y = gob.home_y = hero.y + 80;
    gob.floor = gob.home_floor = hero.floor;
    const uint32_t gob_id = p.s->population().add_creature(gob).id;
    check(p.s->combat().attack(gob_id), "der Reiter greift an");
    Image striking = running;
    for (int i = 0; i < 400; ++i) {
        p.run(1);
        if (p.s->combat().hero().phase == game::HeroFight::Phase::Strike) {
            striking = render();
            break;
        }
    }
    check(p.s->combat().hero().phase == game::HeroFight::Phase::Strike || p.creature(gob_id)->dead,
          "der Reiter schlägt zu");
    // Zu Fuß ohne Pferd zeichnet der Held allein und sitzt tiefer.
    hs.dismount();
    p.run(2);
    const Image on_foot = render();
    check(painted(on_foot) < painted(standing), "zu Fuß weniger Fläche als im Sattel");
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "horse-ride-stand.bmp"), standing);
        save_bmp(path_join(out, "horse-ride-run.bmp"), running);
        save_bmp(path_join(out, "horse-ride-strike.bmp"), striking);
        save_bmp(path_join(out, "horse-foot.bmp"), on_foot);
    }
}

// Der Spielstand hält Pferd, Eigentum, Ställe und den Sattel.
SACRED_TEST_DATA(horse_save) {
    Play p(game_dir);
    check(buy_and_mount(p), "gekauft und aufgesessen");
    game::Horses& hs = p.s->horses();
    const uint32_t horse = p.horse;
    p.run(10);
    const std::vector<uint8_t> data = interact::save_game(*p.s, *p.in);
    const double run = p.s->game().config().run_speed;
    const size_t stalls = hs.stalls().size();
    // In eine frische Sitzung laden.
    Play q(game_dir);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(data.data(), data.size()), &error), "geladen: " + error);
    game::Horses& hq = q.s->horses();
    check(hq.riding() && hq.mount() == horse && hq.own() == horse, "der Held reitet noch");
    check(q.s->game().config().run_speed == run && q.s->character().rider().on, "Tempo und Sattel wie vorher");
    check(hq.stalls().size() == stalls && stalls > 0, "Ställe " + num(long(stalls)));
    const game::HorseInfo* i = hq.info(horse);
    check(i && i->owned && i->stamp == 0, "Eigentum und Marke");
    // Absteigen und noch einmal speichern: ohne Sattel.
    hq.dismount();
    const std::vector<uint8_t> again = interact::save_game(*q.s, *q.in);
    Play r(game_dir);
    check(interact::load_game(*r.s, *r.in, ByteView(again.data(), again.size()), &error),
          "zweiter Stand geladen: " + error);
    check(!r.s->horses().riding() && r.s->horses().own() == horse && !r.s->character().rider().on &&
              r.s->game().config().run_speed < run,
          "ohne Sattel, das Pferd bleibt das eigene, Tempo zu Fuß");
}

// Ein Stall ohne Ausrüstung belegt 44 Byte: eine Liste davon am Ende des Abschnitts muss sich lesen lassen.
SACRED_TEST(horse_save_stalls_without_gear) {
    sacred::game::SaveWriter w;
    w.u32(1);  // Fassung
    w.u32(0), w.u32(0);
    w.count(0);
    w.count(12);
    for (uint32_t i = 0; i < 12; ++i) {
        w.u32(i), w.i32(0), w.i32(0), w.i32(1);
        w.count(0);
        w.f64(0), w.f64(0), w.i32(0), w.u32(0);
    }
    const std::vector<uint8_t> data = w.take();
    const sacred::game::Horses::Stage st =
        sacred::game::Horses::read(sacred::ByteView(data.data(), data.size()));
    sacred::test::check(st.stalls.size() == 12 && st.stalls[11].trader == 11, "12 Ställe ohne Ausrüstung gelesen");
}
