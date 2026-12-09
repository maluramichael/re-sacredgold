// Erfolge in einer echten Sitzung (Karte #3344): die Sender im Kampf, im Skript-Host, beim Aufheben und im Gold melden
// dem Bus der Sitzung; der Zähler hängt am Bus, der Stand im Spielstand (ACH1). Mit Spieldaten.
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/achievements.h"
#include "game/hero_character.h"
#include "game/savegame.h"
#include "game/session.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "rules/character.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Play(const std::string& game_dir) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.sector_functions = false;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
    }
    void raise_to(int level) {
        s->combat().add_experience(rules::experience_for_level(level - 1) - s->character().experience());
    }
    void frame() { s->update(1.0 / 60.0); }
};

}  // namespace

SACRED_TEST_DATA(achievements_session_senders) {
    Play p(game_dir);
    game::Achievements& ach = p.s->achievements();
    ach.set_definitions(game::builtin_achievements());
    ach.set_active(true);
    std::vector<std::string> fired;
    ach.set_on_unlock([&](const game::AchievementDef& d) { fired.push_back(d.id); });
    int kills = 0, kill_type = 0, kill_level = 0;
    p.s->events().on<events::Kill>([&](const events::Kill& k) {
        ++kills;
        kill_type = k.creature_type;
        kill_level = k.level;
    });

    p.raise_to(3);  // vor start_events: Laden und Start melden nichts
    p.frame();
    check(p.s->events().emitted() == 0 && ach.empty() && kills == 0, "vor start_events nimmt der Bus nichts an");

    p.s->start_events();
    p.frame();
    check(p.s->events().emitted() == 0, "start_events allein meldet kein Gold (Stand wird zur Grundlage)");
    p.raise_to(6);
    check(ach.value("growing") == 6 && ach.unlocked("growing") && fired.size() == 1,
          "Stufenaufstieg: Stufe 6, 'growing'");

    p.s->character().inventory().add_gold(2500);
    p.frame();
    check(ach.value("pocket_money") == 2500 && ach.unlocked("pocket_money"),
          "Gold: ein Zuwachs je Bild, 'pocket_money'");

    p.s->host().quest_event(5, script::QuestEvent::Finished);
    p.s->host().quest_event(5, script::QuestEvent::Lost);  // verloren zählt nicht
    check(ach.value("helping_hand") == 1 && ach.unlocked("helping_hand"), "Quest erledigt, nicht verloren");

    interact::LootItem item;
    item.type = 1712;
    item.level = 3;
    item.values.type = 1712;
    item.values.flags = 7u << 16;  // Qualität 7 (blau)
    const game::Hero& h = p.s->game().hero();
    p.in->restore_ground_item(item, h.x, h.y, h.floor);
    check(!p.in->ground_items().empty() && p.in->click_object(p.in->ground_items().back().object),
          "Gegenstand liegt unter dem Helden und wird aufgehoben");
    check(ach.value("first_find") == 1 && ach.value("magic_touch") == 1 && ach.value("fine_find") == 0,
          "Gegenstand: Anzahl und Qualität 7 (blau, nicht gelb)");

    game::Creature c;
    c.type = 512;
    c.x = c.home_x = h.x + 300;
    c.y = c.home_y = h.y;
    c.floor = c.home_floor = h.floor;
    const uint32_t foe = p.s->population().add_creature(c).id;
    p.s->combat().script_health(foe, 0);
    check(kills == 1 && kill_type == 512 && kill_level >= 0 && ach.value("first_blood") == 0,
          "Tod einer Kreatur ohne den Helden: Ereignis mit Typ, aber kein Zähler");
    p.s->combat().script_health(0, 0);  // der Held fällt
    check(ach.value("first_fall") == 1 && ach.unlocked("first_fall"), "Tod des Helden");

    // Spielstand: Abschnitt ACH1 da, in einer frischen Sitzung zurück.
    const std::vector<uint8_t> saved = interact::save_game(*p.s, *p.in);
    check(game::find_save_section(ByteView(saved.data(), saved.size()), game::kAchievementSaveTag).data != nullptr,
          "der Stand trägt ACH1");
    Play q(game_dir);
    q.s->achievements().set_definitions(game::builtin_achievements());
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(saved.data(), saved.size()), &error), error);
    game::Achievements& back = q.s->achievements();
    check(back.value("pocket_money") == 2500 && back.unlocked("growing") && back.unlocked("first_fall") &&
              back.unlocked_count() == ach.unlocked_count() && !back.active(),
          "nach dem Laden stehen Zähler und Erfolge wieder da, der Zähler selbst bleibt aus bis zur Anwendung");
}

SACRED_TEST_DATA(achievements_session_off_saves_nothing) {
    Play p(game_dir);
    p.s->achievements().set_definitions(game::builtin_achievements());
    p.s->start_events();
    p.raise_to(8);
    p.s->character().inventory().add_gold(5000);
    p.frame();
    check(p.s->achievements().empty() && !p.s->achievements().active(), "aus (Original-Modus): nichts gezählt");
    const std::vector<uint8_t> saved = interact::save_game(*p.s, *p.in);
    check(game::find_save_section(ByteView(saved.data(), saved.size()), game::kAchievementSaveTag).data == nullptr,
          "ohne Zähler kein Abschnitt: der Stand bleibt byte-gleich zu früher");
    Play q(game_dir);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(saved.data(), saved.size()), &error) && q.s->achievements().empty(),
          "ein Stand ohne Abschnitt lädt, ohne Erfolge");
}
