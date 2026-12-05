// Logik des Launchers ohne Fenster (launcher/launcher_logic.h, launcher/zip.h, docs/launcher.md): ZIP lesen und
// Pfadschutz, Mods aus .zip installieren (auch den Beispiel-Mod), Mod-Liste aus load_order.txt und Ordnern,
// Reihenfolge und Speichern, Konflikte über das ModSet der Engine, sacred.ini und launcher.ini.
// Alle Testdateien liegen im Temp-Ordner und werden danach gelöscht.
#include <windows.h>

#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "launcher_logic.h"
#include "mods/mod_set.h"
#include "ui/settings.h"
#include "zip.h"

using namespace sacred;
using namespace sacred::launcher;
using sacred::test::check;

namespace {

std::string temp_dir(const char* name) {
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    const std::string base = path_join(tmp, name);
    CreateDirectoryA(base.c_str(), nullptr);
    return base;
}

void make_dirs(const std::string& path) {
    for (size_t i = 3; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '\\' || path[i] == '/') CreateDirectoryA(path.substr(0, i).c_str(), nullptr);
}

void write_text(const std::string& path, const std::string& text) {
    const size_t cut = path.find_last_of("\\/");
    if (cut != std::string::npos) make_dirs(path.substr(0, cut));
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

std::string read_text(const std::string& path) {
    const std::vector<uint8_t> d = read_file(path);
    return std::string(d.begin(), d.end());
}

void remove_tree(const std::string& dir) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, "*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::string n = fd.cFileName;
            if (n == "." || n == "..") continue;
            const std::string p = path_join(dir, n);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree(p);
            else DeleteFileA(p.c_str());
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(dir.c_str());
}

std::string repo_dir() { return path_join(exe_directory(), "..\\.."); }

// Kleiner ZIP-Schreiber nur für die Tests (APPNOTE 4.3.7, 4.3.12, 4.3.16): Einträge gespeichert oder mit einem
// fertigen Deflate-Strom.
struct TestEntry {
    std::string name;
    std::vector<uint8_t> data;       // unverpackt (für CRC und Größe)
    std::vector<uint8_t> deflated;   // leer: gespeichert (Methode 0)
    bool bad_crc = false;
};

void put16(std::vector<uint8_t>& o, uint32_t v) {
    o.push_back(uint8_t(v));
    o.push_back(uint8_t(v >> 8));
}
void put32(std::vector<uint8_t>& o, uint32_t v) {
    put16(o, v & 0xFFFF);
    put16(o, v >> 16);
}

std::vector<uint8_t> make_zip(const std::vector<TestEntry>& entries) {
    std::vector<uint8_t> out, cd;
    for (const TestEntry& e : entries) {
        const bool deflate = !e.deflated.empty();
        const std::vector<uint8_t>& body = deflate ? e.deflated : e.data;
        uint32_t crc = crc32_iso(e.data.data(), e.data.size());
        if (e.bad_crc) crc ^= 1;
        const uint32_t offset = uint32_t(out.size());
        put32(out, 0x04034b50);
        put16(out, 20);
        put16(out, 0);
        put16(out, deflate ? 8 : 0);
        put32(out, 0);
        put32(out, crc);
        put32(out, uint32_t(body.size()));
        put32(out, uint32_t(e.data.size()));
        put16(out, uint32_t(e.name.size()));
        put16(out, 0);
        out.insert(out.end(), e.name.begin(), e.name.end());
        out.insert(out.end(), body.begin(), body.end());
        put32(cd, 0x02014b50);
        put16(cd, 20);
        put16(cd, 20);
        put16(cd, 0);
        put16(cd, deflate ? 8 : 0);
        put32(cd, 0);
        put32(cd, crc);
        put32(cd, uint32_t(body.size()));
        put32(cd, uint32_t(e.data.size()));
        put16(cd, uint32_t(e.name.size()));
        put16(cd, 0);
        put16(cd, 0);
        put16(cd, 0);
        put16(cd, 0);
        put32(cd, 0);
        put32(cd, offset);
        cd.insert(cd.end(), e.name.begin(), e.name.end());
    }
    const uint32_t cd_offset = uint32_t(out.size());
    out.insert(out.end(), cd.begin(), cd.end());
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, uint32_t(entries.size()));
    put16(out, uint32_t(entries.size()));
    put32(out, uint32_t(cd.size()));
    put32(out, cd_offset);
    put16(out, 0);
    return out;
}

TestEntry text_entry(const std::string& name, const std::string& text) {
    TestEntry e;
    e.name = name;
    e.data.assign(text.begin(), text.end());
    return e;
}

// "Hello mods! Hello mods! Hello mods! Hello launcher." als roher Deflate-Strom (feste Huffman-Codes mit
// Rückverweisen), erzeugt mit zlib.compressobj(9, DEFLATED, -15); CRC-32 0x66b987e9.
const char kHello[] = "Hello mods! Hello mods! Hello mods! Hello launcher.";
const uint8_t kHelloDeflate[] = {0xf3, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0xcd, 0x4f, 0x29, 0x56, 0x54, 0xf0,
                                 0xc0, 0xcb, 0xce, 0x49, 0x2c, 0xcd, 0x4b, 0xce, 0x48, 0x2d, 0xd2, 0x03, 0x00};

// Ein Mod-Ordner mit mod.ini und Inhalt für die Konfliktprüfung.
void write_mod(const std::string& mods, const std::string& folder, const std::string& name, const std::string& min_engine,
               const std::string& price, const std::string& text) {
    const std::string dir = path_join(mods, folder);
    write_text(path_join(dir, "mod.ini"), "[mod]\nname = " + name + "\nversion = 1.0\nauthor = Test\ndescription = " + name +
                                              " description\n" + (min_engine.empty() ? "" : "min_engine = " + min_engine + "\n"));
    make_dirs(path_join(dir, "textures"));
    write_file(path_join(dir, "textures\\UI_MAIN_SKY.tga"), encode_tga(Image(2, 2, 0xff112233u)));
    write_text(path_join(dir, "tables\\Weapon.csv"), "id,price\n7901," + price + "\n");
    write_text(path_join(dir, "text\\us.txt"), "UI_OK=" + text + "\n");
    write_text(path_join(dir, "netscript\\bin\\NetScript\\f.nsa"), "funktion \"Launcher_Test\"\n  IncVar 01:\"LauncherZaehler\" 0B:1\nende\n");
}

bool has_conflict(const std::vector<LauncherConflict>& list, const std::string& what, const std::string& winner,
                  const std::string& loser) {
    for (const LauncherConflict& c : list)
        if (c.what.find(what) != std::string::npos && c.winner == winner && c.loser == loser) return true;
    return false;
}

}  // namespace

SACRED_TEST(launcher_zip_reader) {
    const std::string base = temp_dir("sacred_launcher_zip");
    TestEntry packed = text_entry("mod/readme.txt", kHello);
    packed.deflated.assign(kHelloDeflate, kHelloDeflate + sizeof(kHelloDeflate));
    const std::string zip = path_join(base, "test.zip");
    write_file(zip, make_zip({text_entry("mod/", ""), text_entry("mod/mod.ini", "name = Z\n"), packed}));
    try {
        ZipReader z(zip);
        check(z.entries().size() == 3, "ZIP: drei Einträge im zentralen Verzeichnis");
        check(z.entries()[0].directory && !z.entries()[1].directory, "ZIP: Ordnereintrag erkannt");
        check(std::string(reinterpret_cast<const char*>(z.read(z.entries()[1]).data()), 9) == "name = Z\n",
              "ZIP: gespeicherter Eintrag gelesen");
        const std::vector<uint8_t> hello = z.read(z.entries()[2]);
        check(z.entries()[2].method == 8 && std::string(hello.begin(), hello.end()) == kHello,
              "ZIP: Deflate-Eintrag mit dem eigenen Inflate entpackt");
        check(z.entries()[2].crc == 0x66b987e9u, "ZIP: CRC-32 wie zlib");
    } catch (const std::exception& e) {
        check(false, std::string("ZIP lesen: ") + e.what());
    }
    TestEntry bad = text_entry("x.txt", "abc");
    bad.bad_crc = true;
    write_file(zip, make_zip({bad}));
    bool threw = false;
    try {
        ZipReader z(zip);
        z.read(z.entries()[0]);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "ZIP: falsche CRC-32 wirft");
    write_text(zip, "kein zip, nur Text");
    threw = false;
    try {
        ZipReader z(zip);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "ZIP: Datei ohne Verzeichnisende wirft");

    std::string clean;
    check(safe_zip_path("mod/textures/A.png", &clean) && clean == "mod/textures/A.png", "Pfad: normaler Name bleibt");
    check(safe_zip_path("mod\\./sub//b.txt", &clean) && clean == "mod/sub/b.txt", "Pfad: Backslash, ./ und // bereinigt");
    const char* const bad_names[] = {"../evil.txt", "mod/../../evil.txt", "/etc/passwd", "\\\\server\\share\\x",
                                     "C:/Windows/x.dll", "C:x.txt", "mod/a.txt:stream", "mod/...", "mod/.. /x",
                                     "mod/NUL.txt", "mod/com1", "", "./"};
    bool all_refused = true;
    for (const char* n : bad_names)
        if (safe_zip_path(n, &clean)) {
            all_refused = false;
            check(false, std::string("Pfad abgelehnt: ") + n);
        }
    check(all_refused, "Pfad: .., absolute Pfade, Laufwerke, Datenströme, Gerätenamen und leere Namen abgelehnt");
    remove_tree(base);
}

SACRED_TEST(launcher_install_zip) {
    const std::string base = temp_dir("sacred_launcher_install");
    remove_tree(base);
    make_dirs(base);
    const std::string mods = path_join(base, "mods");
    make_dirs(mods);

    // Gemeinsamer oberster Ordner wird der Mod-Ordner.
    const std::string zip1 = path_join(base, "irgendwas.zip");
    write_file(zip1, make_zip({text_entry("nightsky/mod.ini", "name = Night Sky\nversion = 2.0\n"),
                               text_entry("nightsky/text/us.txt", "UI_OK=Fine\n"), text_entry("__MACOSX/nightsky/._mod.ini", "x")}));
    InstallResult r = install_mod_zip(zip1, mods, false);
    check(r.ok && r.folder == "nightsky" && r.files == 2, "Installieren: Ordner aus dem Archiv, __MACOSX übergangen (" + r.error + ")");
    check(file_exists(path_join(mods, "nightsky\\text\\us.txt")), "Installieren: Datei im Unterordner geschrieben");
    r = install_mod_zip(zip1, mods, false);
    check(!r.ok && r.exists, "Installieren: vorhandener Ordner wird gemeldet, nicht überschrieben");
    write_file(zip1, make_zip({text_entry("nightsky/mod.ini", "name = Night Sky\nversion = 2.1\n")}));
    r = install_mod_zip(zip1, mods, true);
    check(r.ok && read_text(path_join(mods, "nightsky\\mod.ini")).find("2.1") != std::string::npos &&
              file_exists(path_join(mods, "nightsky\\text\\us.txt")),
          "Installieren mit Überschreiben: Datei ersetzt, andere bleiben");

    // Dateien direkt im Archiv: Name der .zip wird der Ordner.
    const std::string zip2 = path_join(base, "loose_mod.zip");
    write_file(zip2, make_zip({text_entry("mod.ini", "name = Loose\n"), text_entry("text/us.txt", "1043=Hi\n")}));
    r = install_mod_zip(zip2, mods, false);
    check(r.ok && r.folder == "loose_mod" && file_exists(path_join(mods, "loose_mod\\mod.ini")),
          "Installieren: lose Dateien landen im Ordner mit dem Namen der .zip");

    // Unsichere Pfade: nichts wird geschrieben, auch nicht die harmlosen Einträge davor.
    const std::string zip3 = path_join(base, "evil.zip");
    write_file(zip3, make_zip({text_entry("evil/mod.ini", "name = Evil\n"), text_entry("evil/../../escaped.txt", "x")}));
    r = install_mod_zip(zip3, mods, false);
    check(!r.ok && !directory_exists(path_join(mods, "evil")) && !file_exists(path_join(base, "escaped.txt")),
          "Installieren: \"..\" lehnt das ganze Archiv ab, nichts geschrieben");
    write_file(zip3, make_zip({text_entry("C:/evil.txt", "x")}));
    r = install_mod_zip(zip3, mods, false);
    check(!r.ok && !directory_exists(path_join(mods, "evil")), "Installieren: Laufwerkspfad abgelehnt");
    write_file(zip3, make_zip({text_entry("/evil.txt", "x")}));
    r = install_mod_zip(zip3, mods, false);
    check(!r.ok, "Installieren: absoluter Pfad abgelehnt");
    TestEntry broken = text_entry("broken/mod.ini", "name = Broken\n");
    broken.bad_crc = true;
    write_file(zip3, make_zip({text_entry("broken/a.txt", "ok"), broken}));
    r = install_mod_zip(zip3, mods, false);
    check(!r.ok && !directory_exists(path_join(mods, "broken")), "Installieren: falsche CRC-32 lässt keinen halben Mod zurück");

    // Der Beispiel-Mod aus dem Repository als .zip: installiert, in die Liste aufgenommen, lädt in der Engine.
    const std::string ex = path_join(repo_dir(), "mods-example\\beispiel");
    const char* const files[] = {"mod.ini", "textures/UI_MAIN_SKY.png", "text/us.txt", "tables/Weapon.csv",
                                 "netscript/bin/NetScript/beispiel.nsa"};
    std::vector<TestEntry> entries;
    for (const char* f : files) {
        std::string native = f;
        for (char& c : native)
            if (c == '/') c = '\\';
        TestEntry e;
        e.name = std::string("beispiel/") + f;
        e.data = read_file(path_join(ex, native));
        entries.push_back(e);
    }
    const std::string zip4 = path_join(base, "beispiel.zip");
    write_file(zip4, make_zip(entries));
    r = install_mod_zip(zip4, mods, false);
    check(r.ok && r.folder == "beispiel" && r.files == 5, "Beispiel-Mod aus .zip installiert");
    std::vector<LauncherMod> list = scan_mods(mods);
    const size_t row = add_installed(list, mods, "beispiel");
    check(row < list.size() && list[row].active && list[row].name == "Beispiel-Mod: Abendhimmel" && list[row].version == "1.0",
          "Beispiel-Mod aktiv in der Liste, Name und Version aus mod.ini");
    std::string err;
    check(save_load_order(mods, list, &err), "load_order.txt gespeichert");
    const std::shared_ptr<const ModSet> set = ModSet::load(game_dir, mods);
    check(set->mods().size() == 1 && set->mods()[0].folder == "beispiel" && set->texture("UI_MAIN_SKY.TGA") != nullptr,
          "Engine lädt den installierten Beispiel-Mod (Himmel ersetzt)");
    check(find_conflicts(game_dir, mods, list).empty(), "Beispiel-Mod allein: keine Konflikte");
    remove_tree(base);
}

SACRED_TEST(launcher_mod_list) {
    const std::string mods = temp_dir("sacred_launcher_list");
    remove_tree(mods);
    make_dirs(mods);
    write_text(path_join(mods, "alpha\\mod.ini"), "name = Alpha\nversion = 1.2\nautor = Jemand\nbeschreibung = Erster\n");
    write_text(path_join(mods, "charlie\\text\\us.txt"), "UI_OK=C\n");
    write_text(path_join(mods, "bravo\\mod.ini"), "name = Bravo\nmin_engine = 99.0\n");
    write_text(path_join(mods, "delta\\mod.ini"), "name = Delta\n");
    make_dirs(path_join(mods, ".hidden"));
    write_text(path_join(mods, "load_order.txt"), "# Kommentar von Hand\nalpha\n# charlie\nmissing\nalpha\n");

    std::vector<LauncherMod> list = scan_mods(mods);
    check(list.size() == 5, "Liste: alpha, charlie, missing, bravo, delta (" + std::to_string(list.size()) + ")");
    if (list.size() == 5) {
        check(list[0].folder == "alpha" && list[0].active && list[0].name == "Alpha" && list[0].author == "Jemand" &&
                  list[0].description == "Erster",
              "Liste: aktiver Mod mit mod.ini (deutsche Schlüssel)");
        check(list[1].folder == "charlie" && !list[1].active && !list[1].has_ini && list[1].name == "charlie",
              "Liste: \"# charlie\" ist ausgeschaltet, Name = Ordner");
        check(list[2].folder == "missing" && list[2].active && !list[2].exists, "Liste: fehlender Ordner bleibt sichtbar");
        check(list[3].folder == "bravo" && !list[3].active && list[3].too_new() && !list[0].too_new(),
              "Liste: nicht eingetragene Ordner hinten, zu hohe min_engine erkannt");
        check(list[4].folder == "delta", "Liste: übrige Ordner nach Namen, \".hidden\" fehlt, doppelte Zeile einmal");
    }

    // Reihenfolge ändern und speichern.
    check(move_mod(list, 0, -1) == 0, "Hoch am Anfang: bleibt");
    check(move_mod(list, 3, +1) == 4 && list[4].folder == "bravo", "Runter: bravo ans Ende");
    check(move_mod(list, 4, +1) == 4, "Runter am Ende: bleibt");
    check(move_mod(list, 1, -1) == 0 && list[0].folder == "charlie", "Hoch: charlie nach oben");
    list[0].active = true;   // charlie
    list[3].active = true;   // delta
    std::string err;
    check(save_load_order(mods, list, &err), "load_order.txt geschrieben");
    const std::string text = read_text(path_join(mods, "load_order.txt"));
    check(text.find("\ncharlie\nalpha\nmissing\ndelta\n# bravo\n") != std::string::npos,
          "load_order.txt: aktive in Reihenfolge, ausgeschaltete als \"# ordner\"");
    const std::vector<LauncherMod> again = scan_mods(mods);
    bool same = again.size() == list.size();
    for (size_t i = 0; same && i < list.size(); ++i) same = again[i].folder == list[i].folder && again[i].active == list[i].active;
    check(same, "load_order.txt: neu gelesen gleiche Liste und Schalter");
    const std::shared_ptr<const ModSet> set = ModSet::load("", mods);
    check(set->mods().size() == 3 && set->mods()[0].folder == "charlie" && set->mods()[2].folder == "delta",
          "Engine liest die Datei des Launchers: charlie, alpha, delta aktiv (missing übersprungen)");

    const size_t pos = add_installed(list, mods, "bravo");
    check(list[pos].folder == "bravo" && list[pos].active, "add_installed: vorhandener Eintrag wird eingeschaltet");
    write_text(path_join(mods, "echo\\mod.ini"), "name = Echo\n");
    const size_t epos = add_installed(list, mods, "echo");
    check(epos == list.size() - 1 && list[epos].active && list[epos].name == "Echo", "add_installed: neuer Mod hinter dem letzten aktiven");
    check(scan_mods(path_join(mods, "gibtsnicht")).empty(), "Fehlender Mods-Ordner: leere Liste");
    remove_tree(mods);
}

SACRED_TEST(launcher_conflicts) {
    const std::string mods = temp_dir("sacred_launcher_conflicts");
    remove_tree(mods);
    make_dirs(mods);
    write_mod(mods, "one", "Mod One", "", "100", "One");
    write_mod(mods, "two", "Mod Two", "", "200", "Two");
    write_mod(mods, "future", "Mod Future", "99.0", "300", "Future");
    write_text(path_join(mods, "load_order.txt"), "one\ntwo\nfuture\n");
    std::vector<LauncherMod> list = scan_mods(mods);
    std::vector<LauncherConflict> c = find_conflicts(game_dir, mods, list);
    check(c.size() == 4, "Konflikte: Textur, Tabellenzelle, Text, Skriptfunktion (" + std::to_string(c.size()) + ")");
    check(has_conflict(c, "textures/UI_MAIN_SKY", "Mod One", "Mod Two"), "Konflikt Textur: oberer Mod gewinnt");
    check(has_conflict(c, "tables/weapon 7901.price", "Mod One", "Mod Two"), "Konflikt Tabellenzelle");
    check(has_conflict(c, "text/us: UI_OK", "Mod One", "Mod Two"), "Konflikt Text");
    check(has_conflict(c, "netscript bin/netscript: Launcher_Test", "Mod One", "Mod Two"), "Konflikt NetScript-Funktion");
    bool future = false;
    for (const LauncherConflict& x : c) future = future || x.winner == "Mod Future" || x.loser == "Mod Future";
    check(!future, "Mod mit zu hoher min_engine nimmt nicht teil (die Engine überspringt ihn)");

    move_mod(list, 1, -1);
    c = find_conflicts(game_dir, mods, list);
    check(c.size() == 4 && has_conflict(c, "textures/UI_MAIN_SKY", "Mod Two", "Mod One") &&
              has_conflict(c, "netscript", "Mod Two", "Mod One"),
          "Konflikte nach dem Tauschen: jetzt gewinnt Mod Two");
    list[1].active = false;
    check(find_conflicts(game_dir, mods, list).empty(), "Ein Mod ausgeschaltet: keine Konflikte");
    remove_tree(mods);
}

SACRED_TEST(launcher_settings) {
    const std::string dir = temp_dir("sacred_launcher_settings");
    // sacred.ini im Format der Engine (engine/ui/settings.h).
    const std::string ini = path_join(dir, "sacred.ini");
    write_text(ini, "# von Hand\nresolution = 2560x1080\nwindow = borderless\nvsync = 0\nui_scale = 1.25\nmusic_volume = 40\n");
    UiSettings s;
    check(load_settings(ini, &s) && s.width == 2560 && s.height == 1080 && s.mode == WindowMode::Borderless && !s.vsync &&
              s.ui_scale == 1.25f && s.music_volume == 40 && s.renderer == "auto",
          "sacred.ini gelesen (Werte von Hand)");
    s.width = 3840;
    s.height = 2160;
    s.mode = WindowMode::Exclusive;
    s.renderer = "gdi";
    s.ui_integer = true;
    check(save_settings(ini, s), "sacred.ini geschrieben");
    UiSettings t;
    check(load_settings(ini, &t) && t == s && t.music_volume == 40, "sacred.ini Rundreise, Lautstärke bleibt erhalten");

    LauncherConfig c;
    c.game_dir = "D:\\Spiele\\Sacred Gold";
    c.close_on_play = false;
    c.args = "-preview menu";
    const std::string cfg = path_join(dir, "launcher.ini");
    check(save_launcher_config(cfg, c), "launcher.ini geschrieben");
    LauncherConfig d;
    check(load_launcher_config(cfg, &d) && d.game_dir == c.game_dir && !d.close_on_play && d.args == "-preview menu",
          "launcher.ini Rundreise");
    check(parse_launcher_config("").close_on_play, "launcher.ini: Vorgabe schließt beim Spielen");

    int w = 0, h = 0;
    check(parse_resolution("1920 x 1080", &w, &h) && w == 1920 && h == 1080, "Auflösung \"1920 x 1080\"");
    check(parse_resolution("2560x1080", &w, &h) && w == 2560, "Auflösung \"2560x1080\"");
    check(parse_resolution(" 800*600 ", &w, &h) && w == 800 && h == 600, "Auflösung \"800*600\"");
    check(!parse_resolution("100x100", &w, &h) && !parse_resolution("1920x", &w, &h) && !parse_resolution("abc", &w, &h) &&
              !parse_resolution("1920x1080x32", &w, &h),
          "Auflösung: zu klein, unvollständig und Müll abgelehnt");
    check(engine_arguments("C:\\Sacred\\", "C:\\x\\mods", "-preview menu") ==
              "-data \"C:\\Sacred\\.\" -mods \"C:\\x\\mods\" -preview menu",
          "Kommandozeile der Engine: -data und -mods in Anführungszeichen, kein Backslash vor dem Anführungszeichen");
    DeleteFileA(ini.c_str());
    DeleteFileA(cfg.c_str());
    RemoveDirectoryA(dir.c_str());
}
