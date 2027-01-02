// Auto-Save der Engine (flow/autosave.h, Karte #3343): Zeitgeber, Kampfaufschub, Rotation, nie im Original-Modus,
// atomares Schreiben. Alles ohne Fenster und ohne Spieldaten.
#include "platform/os.h"

#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "flow/autosave.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "re/menu_standard.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

using namespace sacred;
using sacred::flow::Autosave;
using sacred::flow::AutosaveConfig;
using sacred::flow::AutosaveContext;
using sacred::flow::AutosaveFrame;
using sacred::flow::AutosaveWait;
using sacred::test::check;

namespace {

AutosaveConfig on_config(double minutes = 5, int slots = 3) {
    AutosaveConfig c;
    c.on = true;
    c.minutes = minutes;
    c.slots = slots;
    return c;
}

AutosaveFrame playing(double dt = 0.5) {
    AutosaveFrame f;
    f.dt = dt;
    f.active = true;
    f.can_save = true;
    return f;
}

// Läuft aktive Spielzeit, bis der Auto-Save auslöst; gibt die Sekunden zurück, -1 nach limit.
double seconds_until_save(Autosave& a, AutosaveFrame f, double limit) {
    const int frames = int(limit / f.dt);
    for (int i = 0; i < frames; ++i)
        if (a.update(f)) return double(i + 1) * f.dt;
    return -1;
}

SaveFileData head(int slot, int64_t time) {
    SaveFileData h;
    h.slot = slot;
    h.time = time;
    return h;
}

}  // namespace

SACRED_TEST(autosave_timer) {
    Autosave a;
    a.configure(on_config());
    check(seconds_until_save(a, playing(), 299.0) < 0, "vor Ablauf der 5 Minuten kein Speichern");
    check(seconds_until_save(a, playing(), 2.0) > 0, "nach 5 Minuten aktiver Spielzeit löst er aus");
    a.saved();
    check(a.seconds_left() > 299.0, "saved() setzt den Zeitgeber zurück");

    // Nur aktive Spielzeit zählt: Menü, Fenster, Karte und Ladebild nicht.
    AutosaveFrame idle = playing();
    idle.active = false;
    check(seconds_until_save(a, idle, 3600.0) < 0, "ohne aktive Spielzeit nie");
    // Ein Hänger (ein Bild von 100 s) zählt höchstens eine Sekunde.
    Autosave b;
    b.configure(on_config(1));
    const AutosaveFrame hang = playing(100.0);
    check(!b.update(hang) && b.seconds_left() > 58.0, "ein einzelnes Bild zählt höchstens 1 s");
    // Ausgeschaltet nie.
    Autosave off;
    off.configure(AutosaveConfig());
    check(seconds_until_save(off, playing(), 7200.0) < 0, "ausgeschaltet nie");
    // Kürzerer Abstand (Startschalter -autosave-minutes).
    Autosave quick;
    quick.configure(on_config(0.1));
    const double t = seconds_until_save(quick, playing(0.25), 30.0);
    check(t > 5.9 && t < 6.5, "0,1 Minuten: nach 6 s");
}

SACRED_TEST(autosave_combat_deferral) {
    Autosave a;
    a.configure(on_config(1));
    AutosaveFrame fight = playing();
    fight.in_combat = true;
    // Der Abstand läuft im Kampf ab, gespeichert wird nicht.
    check(seconds_until_save(a, fight, 100.0) < 0 && a.waiting() == AutosaveWait::Combat,
          "im Kampf aufgeschoben, Wartegrund Kampf");
    // Kampf vorbei: erst nach 3 ruhigen Sekunden.
    const double calm = seconds_until_save(a, playing(), 10.0);
    check(calm >= 3.0 && calm <= 3.5, "gespeichert 3 s nach dem Kampfende");
    // Ein neuer Treffer in der Ruhezeit setzt sie zurück.
    Autosave b;
    b.configure(on_config(1));
    seconds_until_save(b, fight, 61.0);
    check(!b.update(playing()) && !b.update(playing()) && !b.update(playing()), "Ruhezeit läuft");
    b.update(fight);
    check(!b.update(playing()) && !b.update(playing()), "ein Treffer in der Ruhezeit beginnt sie neu");
    // Höchstwartezeit: Dauerkampf, nach 180 s wird trotzdem gespeichert.
    Autosave c;
    c.configure(on_config(1));
    const double t = seconds_until_save(c, fight, 600.0);
    check(t > 60.0 + 179.0 && t < 60.0 + 182.0, "Höchstwartezeit 180 s nach Ablauf des Abstands");
    // Ohne Kampfaufschub gleich.
    Autosave d;
    AutosaveConfig no_wait = on_config(1);
    no_wait.wait_combat = false;
    d.configure(no_wait);
    const double u = seconds_until_save(d, fight, 600.0);
    check(u > 59.0 && u < 61.0, "ohne Kampfaufschub auch im Kampf");
}

SACRED_TEST(autosave_busy_save_now_retry) {
    Autosave a;
    a.configure(on_config(1));
    AutosaveFrame blocked = playing();
    blocked.can_save = false;  // Held tot, Wechsel anhängig
    check(seconds_until_save(a, blocked, 200.0) < 0 && a.waiting() == AutosaveWait::Busy,
          "fällig, aber nicht speicherbar: wartet");
    check(seconds_until_save(a, playing(), 2.0) > 0, "speicherbar: gleich");

    // Jetzt speichern: sofort, auch im Kampf, nicht ohne Erlaubnis, nicht ausgeschaltet.
    Autosave b;
    b.configure(on_config());
    AutosaveFrame now = playing();
    now.save_now = true;
    now.in_combat = true;
    check(b.update(now), "Jetzt speichern gilt sofort, auch im Kampf");
    now.can_save = false;
    check(!b.update(now), "Jetzt speichern nicht, wenn nicht speicherbar");
    Autosave off;
    now.can_save = true;
    check(!off.update(now), "Jetzt speichern nicht, wenn der Auto-Save aus ist");

    // Gescheitert: neuer Versuch nach 10 s.
    Autosave c;
    c.configure(on_config(1));
    check(seconds_until_save(c, playing(), 61.0) > 0, "fällig");
    c.failed();
    const double again = seconds_until_save(c, playing(), 30.0);
    check(again >= 10.0 && again <= 10.5, "nach einem Fehler erst nach 10 s wieder");

    // Neue Sitzung: der Abstand beginnt neu.
    c.saved();
    seconds_until_save(c, playing(), 30.0);
    c.reset();
    check(c.seconds_left() > 59.9, "reset(): Abstand beginnt neu");
}

SACRED_TEST(autosave_never_in_original_mode) {
    const AutosaveContext ctx;
    check(flow::effective_config(on_config(), ctx).on, "im gewöhnlichen Modus gilt die Einstellung");
    std::vector<AutosaveContext> banned(4);
    banned[0].original_mode = true;
    banned[1].autopilot = true;
    banned[2].background = true;
    banned[3].multiplayer_guest = true;
    int silent = 0;
    for (const AutosaveContext& b : banned) {
        Autosave a;
        a.configure(flow::effective_config(on_config(0.05), b));
        AutosaveFrame f = playing();
        f.save_now = true;
        silent += seconds_until_save(a, f, 600.0) < 0 ? 1 : 0;
    }
    check(silent == 4, "Original-Modus, Autopilot, Hintergrund und Gast: nie, auch nicht mit Taste");
    check(flow::effective_config(on_config(5, 99), ctx).slots == 10 &&
              flow::effective_config(on_config(5, 0), ctx).slots == 1,
          "Plätze auf 1 bis 10 begrenzt");
}

SACRED_TEST(autosave_rotation) {
    check(Autosave::pick_slot({}, 3, "") == 97, "leer: der erste der obersten drei Plätze");
    check(Autosave::pick_slot({head(97, 10)}, 3, "") == 98 &&
              Autosave::pick_slot({head(97, 10), head(98, 20)}, 3, "") == 99,
          "freie Plätze zuerst");
    const std::vector<SaveFileData> full = {head(97, 300), head(98, 100), head(99, 200)};
    check(Autosave::pick_slot(full, 3, "") == 98, "alle belegt: der älteste");
    check(Autosave::pick_slot({head(97, 5), head(98, 5), head(99, 5)}, 3, "") == 97,
          "gleiche Zeit: der niedrigere Platz");
    check(Autosave::pick_slot({}, 1, "") == 99 && Autosave::pick_slot({head(99, 1)}, 1, "") == 99,
          "ein Platz: immer 99");
    check(Autosave::pick_slot({}, 10, "") == 90 && Autosave::pick_slot({}, 99, "") == 90 &&
              Autosave::pick_slot({}, 0, "") == 99,
          "Zahl der Plätze auf 1 bis 10 begrenzt");
    // Schnellspeicher, manuelle Stände und Reste eines früheren größeren Bereichs zählen nicht.
    const std::vector<SaveFileData> other = {head(0, 1), head(1, 1), head(50, 1), head(96, 1), head(98, 7)};
    check(Autosave::pick_slot(other, 3, "") == 97,
          "Platz 0, manuelle Plätze und 96 (außerhalb von drei) werden übergangen");
    const std::string name = Autosave::name_at(1765000000);
    check(name.size() == 14 && name.compare(0, 9, "Autosave ") == 0 && name[11] == ':', "Name \"Autosave HH:MM\"");
}

namespace {

std::string temp_dir_for_autosave() {
    return path_join(temp_directory(), "sacred_autosave_test");
}

void clean_store(const SaveStore& st) {
    for (int i = 0; i < kOriginalSaveSlots; ++i) st.remove(i);
    for (const int i : {97, 98, 99}) {
        const std::string p = path_join(st.dir(), SaveStore::file_name(i)) + ".tmp";
        re::remove_dir(p);
        re::remove_file(p);
    }
}

// The head of a state as game/savegame.cpp writes it.
std::vector<uint8_t> state_head(uint32_t hero_class, bool underworld, const std::string& name) {
    game::SaveWriter w;
    w.u32(game::kSaveMagic);
    w.u32(game::kSaveVersion);
    w.u32(hero_class);
    w.u32(0);
    w.boolean(underworld);
    w.u8(0);
    w.u32(1);
    w.u32(1);
    w.f64(0);
    w.str(name);
    return w.take();
}

SaveFileData state_of(int slot, int64_t time, uint8_t fill) {
    SaveFileData s;
    s.slot = slot;
    s.name = "Stand " + std::to_string(slot);
    s.time = time;
    s.state.assign(64, fill);
    return s;
}

}  // namespace

// Rotation über die Dateien: Platz 0 und manuelle Stände bleiben, und der erste freie Platz für manuelle Stände
// übergeht 90 bis 99.
SACRED_TEST(autosave_rotation_on_disk) {
    const std::string dir = temp_dir_for_autosave();
    const SaveStore st(dir);
    clean_store(st);
    check(st.write(state_of(0, 1000, 0xA0)) && st.write(state_of(1, 1000, 0xA1)) && st.write(state_of(7, 1000, 0xA7)),
          "Schnellspeicher und manuelle Stände geschrieben");
    std::vector<int> used;
    for (int i = 0; i < 7; ++i) {
        const int slot = Autosave::pick_slot(st.list(), 3, "");
        used.push_back(slot);
        check(st.write(state_of(slot, 2000 + i, uint8_t(i))), "Auto-Save geschrieben");
    }
    check(used == std::vector<int>({97, 98, 99, 97, 98, 99, 97}), "Rotation 97, 98, 99, dann wieder der älteste");
    SaveFileData r;
    check(st.read(0, &r) && r.state[0] == 0xA0 && st.read(1, &r) && r.state[0] == 0xA1 && st.read(7, &r) &&
              r.state[0] == 0xA7 && st.list().size() == 6,
          "Schnellspeicher und manuelle Stände unberührt, genau drei Auto-Saves dazu");
    check(
        st.read(97, &r) && r.state[0] == 6 && st.read(98, &r) && r.state[0] == 4 && st.read(99, &r) && r.state[0] == 5,
        "die jüngsten drei Stände liegen in den drei Plätzen");

    // Manuelle Stände nehmen nie die Plätze 90 bis 99: voll heißt voll.
    for (int i = 1; i < kAutoSaveFirstSlot; ++i)
        if (i != 1 && i != 7) st.write(state_of(i, 3000, 1));
    check(st.free_slot() == -1, "erster freier Platz liegt unter 90: bei 1 bis 89 belegt keiner frei");
    st.remove(40);
    check(st.free_slot() == 40, "erster freier Platz ist wieder 40");
    for (int i = 1; i < kAutoSaveFirstSlot; ++i) st.remove(i);
    clean_store(st);
    re::remove_dir(dir);
}

constexpr bool kAncaria = false, kUnderworld = true;  // the campaign of a hero

// Card SAC-9355: a second hero must not overwrite the auto-saves of the first. The heads come from the state, so the
// auto-saves written before this rule belong to their hero too.
SACRED_TEST(autosave_slots_per_hero) {
    const std::string dir = temp_dir_for_autosave();
    const SaveStore st(dir);
    clean_store(st);
    const std::string anna = flow::hero_key(1, kAncaria, "Anna"), boris = flow::hero_key(3, kUnderworld, "Boris");
    const auto save = [&st](const std::string& key, uint32_t cls, bool underworld, const char* name, int64_t time) {
        SaveFileData d = state_of(Autosave::pick_slot(flow::auto_save_heads(st), 3, key), time, 0);
        d.state = state_head(cls, underworld, name);
        check(st.write(d), "auto-save written");
        return d.slot;
    };
    std::vector<int> a, b;
    for (int i = 0; i < 4; ++i) a.push_back(save(anna, 1, kAncaria, "Anna", 1000 + i));
    for (int i = 0; i < 4; ++i) b.push_back(save(boris, 3, kUnderworld, "Boris", 2000 + i));
    check(a == std::vector<int>({97, 98, 99, 97}), "the first hero keeps 97 to 99");
    check(b == std::vector<int>({90, 91, 92, 90}), "the second hero gets three slots of its own");
    save("5 a Cara", 5, kAncaria, "Cara", 3000);
    save("5 a Cara", 5, kAncaria, "Cara", 3001);
    save("5 a Cara", 5, kAncaria, "Cara", 3002);
    std::vector<int> d;
    d.push_back(save("7 a Dana", 7, kAncaria, "Dana", 4000));
    d.push_back(save("7 a Dana", 7, kAncaria, "Dana", 4001));
    check(d == std::vector<int>({96, 100}), "past 99 the slots go on at 100");
    check(flow::auto_save_heads(st).size() == 11 && save(anna, 1, kAncaria, "Anna", 5000) == 98,
          "every slot is listed, the first hero still rotates over its own");
    clean_store(st);
    re::remove_dir(dir);
}

// A write that fails says why.
SACRED_TEST(autosave_write_error) {
    const std::string dir = temp_dir_for_autosave();
    const SaveStore st(dir);
    clean_store(st);
    re::make_dirs(path_join(dir, SaveStore::file_name(97)) + ".tmp");
    int error = 0;
    check(!st.write(state_of(97, 1000, 1), &error) && error != 0, "the errno of the failed write comes back");
    clean_store(st);
    re::remove_dir(dir);
}

// Atomar: ein Abbruch beim Schreiben (Hilfsdatei halb da) lässt den alten Stand ganz.
SACRED_TEST(autosave_atomic_write) {
    const std::string dir = temp_dir_for_autosave();
    const SaveStore st(dir);
    clean_store(st);
    const SaveFileData old_state = state_of(97, 1000, 0x11);
    check(st.write(old_state), "alter Stand geschrieben");
    const std::string tmp = path_join(dir, SaveStore::file_name(97)) + ".tmp";
    // Abbruch: eine halbe Hilfsdatei von einem früheren Lauf liegt da.
    write_file(tmp, std::vector<uint8_t>(40, 0xEE));
    SaveFileData r;
    check(st.read(97, &r) && r.state == old_state.state && st.list().size() == 1,
          "mit halber Hilfsdatei: der alte Stand ist ganz, die Hilfsdatei steht nicht in der Liste");
    const SaveFileData new_state = state_of(97, 2000, 0x22);
    check(st.write(new_state) && st.read(97, &r) && r.state == new_state.state && !file_exists(tmp),
          "das nächste Schreiben ersetzt die Hilfsdatei und den Stand, die Hilfsdatei verschwindet");

    // Das Schreiben scheitert (an der Stelle der Hilfsdatei steht ein Ordner): der Stand bleibt ganz.
    const SaveFileData kept = state_of(98, 1000, 0x33);
    st.write(kept);
    const std::string blocker = path_join(dir, SaveStore::file_name(98)) + ".tmp";
    re::make_dirs(blocker);
    check(!st.write(state_of(98, 2000, 0x44)) && st.read(98, &r) && r.state == kept.state,
          "Schreiben scheitert (Ordner an der Stelle der Hilfsdatei): als Fehler gemeldet, alter Stand ganz");
    re::remove_dir(blocker);
    clean_store(st);
    re::remove_dir(dir);
}

// Einstellungen: eigene Schlüssel, getrennt von der Option autosave des Optionsfensters (Speicherpunkte der Quests).
SACRED_TEST(autosave_settings_and_menu) {
    const UiSettings d;
    check(d.modern_autosave && d.autosave_minutes == 5 && d.autosave_slots == 3 && d.autosave_wait_combat &&
              d.opt.autosave == 1,
          "Vorgaben: an, 5 Minuten, 3 Plätze, Kampfaufschub; die Quest-Option bleibt 1");
    const UiSettings s = parse_settings(
        "modern_autosave = 0\nautosave_minutes = 20\nautosave_slots = 10\nautosave_wait_combat = 0\n", d);
    check(!s.modern_autosave && s.autosave_minutes == 20 && s.autosave_slots == 10 && !s.autosave_wait_combat &&
              s.opt.autosave == 1,
          "lesen: die vier Schlüssel, opt.autosave unberührt");
    check(parse_settings(format_settings(s), d) == s && !(s == d), "schreiben und lesen, operator== kennt die Felder");
    const UiSettings q = parse_settings("autosave = 0\n", d);
    check(q.opt.autosave == 0 && q.modern_autosave && q.autosave_minutes == 5, "autosave = 0 lässt den Auto-Save an");
    const UiSettings bad =
        parse_settings("autosave_minutes = 0\nautosave_slots = 11\nmodern_autosave = 2\nautosave_wait_combat = x\n", d);
    check(bad == d, "ungültige Werte (0 Minuten, 11 Plätze, 2, Wort) lassen die Vorgabe");
    check(parse_settings("autosave_minutes = 61\n", d).autosave_minutes == 5 &&
              parse_settings("autosave_minutes = 60\n", d).autosave_minutes == 60 &&
              parse_settings("autosave_slots = 1\n", d).autosave_slots == 1,
          "Grenzen 1 bis 60 Minuten, 1 bis 10 Plätze");

    // The auto-save settings stay in Game and the manual action is in Saves.
    InternalMenu menu;
    menu.load(d);
    menu.open();
    const std::vector<std::string> tabs = menu.menu().tabs();
    int saves = 0;
    for (size_t i = 0; i < tabs.size(); ++i)
        if (tabs[i] == re::menu::kTabSaves) saves = int(i);
    menu.select_tab(saves);
    menu.set_value("autosave_minutes", 12);
    menu.set_value("modern_autosave", 0);
    UiSettings out;
    check(menu.take_settings(&out) && out.autosave_minutes == 12 && !out.modern_autosave && out.opt.autosave == 1,
          "Menü ändert die Schlüssel des Auto-Saves, nicht die Option der Quests");
    int row = -1, i = 0;
    for (const re::menu::Entry* e : menu.menu().rows()) {
        if (std::string(e->id) == "autosave_now") row = i;
        ++i;
    }
    menu.select_row(row);
    menu.press(re::menu::Nav::Activate);
    const std::vector<MenuCommand> cmds = menu.take_commands();
    check(row >= 0 && cmds.size() == 1 && cmds[0].kind == MenuCommand::Kind::SaveNow,
          "Zeile \"Jetzt speichern\" gibt den Befehl");
}
