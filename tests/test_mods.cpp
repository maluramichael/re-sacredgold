// Mod-Support (Meilenstein 15): Bildleser TGA/PNG, Ladereihenfolge und Konflikte, Ersatz einzelner Einträge
// (Textur, Modell, Ton, Text, Tabellenzeile, NetScript-Funktion) und der Beispiel-Mod aus mods-example/.
// Testdateien entstehen im Temp-Ordner; die Spieldaten werden nur gelesen.
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "audio/wave.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "gamedata/gamedata.h"
#include "gamedata/sound_pak.h"
#include "gamedata/table_fields.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "mods/mod_set.h"
#include "re/inflate.h"
#include "script/assembler.h"
#include "script/disasm.h"
#include "script/script_tree.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string temp_dir(const char* name) {
    const std::string base = path_join(temp_directory(), name);
    re::make_dirs(base);
    return base;
}

// Legt alle Ordner von path an (Teile mit '\\' oder '/').
void make_dirs(const std::string& path) {
    for (size_t i = 3; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '\\' || path[i] == '/') re::make_dirs(path.substr(0, i));
}

void write_text(const std::string& path, const std::string& text) {
    const size_t cut = path.find_last_of("\\/");
    if (cut != std::string::npos) make_dirs(path.substr(0, cut));
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

void write_bytes(const std::string& path, const std::vector<uint8_t>& data) {
    const size_t cut = path.find_last_of("\\/");
    if (cut != std::string::npos) make_dirs(path.substr(0, cut));
    write_file(path, data);
}

// Löscht einen Ordner samt Inhalt (nur unter dem Temp-Ordner benutzt).
void remove_tree(const std::string& dir) {
    for (const std::string& name : re::list_dir(dir, kOnlyFiles)) re::remove_file(path_join(dir, name));
    for (const std::string& name : re::list_dir(dir, kOnlyFolders)) remove_tree(path_join(dir, name));
    re::remove_dir(dir);
}

bool contains(const std::vector<std::string>& lines, const std::string& part) {
    for (const std::string& l : lines)
        if (l.find(part) != std::string::npos) return true;
    return false;
}

Image test_image(int w, int h) {
    Image img(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            img.at(x, y) = uint32_t((x * 37 + y * 11) & 255) << 24 | uint32_t(x * 40) << 16 | uint32_t(y * 60) << 8 |
                           uint32_t((x + y) * 9);
    img.at(0, 0) = img.at(1, 0) = img.at(2, 0) = 0xff102030u;  // Lauf für RLE
    return img;
}

// Hand-built PNGs for colour types and filters the encoder may not write.

void be32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 3; i >= 0; --i) v.push_back(uint8_t(x >> (8 * i)));
}

void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    be32(out, uint32_t(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, re::crc32(out.data() + start, out.size() - start));
}

struct PngHeader {
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t depth = 8;
    uint8_t color_type = 6;
    uint8_t interlace = 0;
};

std::vector<uint8_t> png_from_rows(PngHeader header, const std::vector<uint8_t>& raw,
                                   const std::vector<uint8_t>& plte = {}, const std::vector<uint8_t>& trns = {}) {
    std::vector<uint8_t> z = {0x78,
                              0x01,
                              0x01,
                              uint8_t(raw.size()),
                              uint8_t(raw.size() >> 8),
                              uint8_t(~raw.size()),
                              uint8_t(~raw.size() >> 8)};
    z.insert(z.end(), raw.begin(), raw.end());
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    be32(z, b << 16 | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    be32(ihdr, header.width);
    be32(ihdr, header.height);
    ihdr.push_back(header.depth);
    ihdr.push_back(header.color_type);
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(header.interlace);
    chunk(out, "IHDR", ihdr);
    if (!plte.empty()) chunk(out, "PLTE", plte);
    if (!trns.empty()) chunk(out, "tRNS", trns);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}

// Unfiltered rows with samples at their full bit depth.
std::vector<uint8_t> make_png(uint32_t w, uint32_t h, int depth, int ctype, bool interlace,
                              const std::function<std::vector<uint32_t>(uint32_t, uint32_t)>& px,
                              const std::vector<uint8_t>& plte = {}, const std::vector<uint8_t>& trns = {}) {
    struct Pass {
        uint32_t x0, y0, dx, dy;
    };
    const Pass none[1] = {{0, 0, 1, 1}};
    const Pass adam[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4},
                          {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
    const Pass* passes = interlace ? adam : none;
    std::vector<uint8_t> raw;
    for (int p = 0; p < (interlace ? 7 : 1); ++p) {
        const Pass& ps = passes[p];
        if (ps.x0 >= w || ps.y0 >= h) continue;
        const uint32_t pw = (w - ps.x0 + ps.dx - 1) / ps.dx, ph = (h - ps.y0 + ps.dy - 1) / ps.dy;
        for (uint32_t y = 0; y < ph; ++y) {
            raw.push_back(0);
            std::vector<uint8_t> row;
            uint32_t acc = 0;
            int bits = 0;
            for (uint32_t x = 0; x < pw; ++x)
                for (uint32_t s : px(ps.x0 + x * ps.dx, ps.y0 + y * ps.dy)) {
                    if (depth == 16) {
                        row.push_back(uint8_t(s >> 8));
                        row.push_back(uint8_t(s));
                    } else if (depth == 8) {
                        row.push_back(uint8_t(s));
                    } else {
                        acc = acc << depth | s;
                        bits += depth;
                        if (bits == 8) {
                            row.push_back(uint8_t(acc));
                            acc = 0;
                            bits = 0;
                        }
                    }
                }
            if (bits) row.push_back(uint8_t(acc << (8 - bits)));
            raw.insert(raw.end(), row.begin(), row.end());
        }
    }
    return png_from_rows({w, h, uint8_t(depth), uint8_t(ctype), uint8_t(interlace)}, raw, plte, trns);
}

bool same(const Image& a, const Image& b) {
    return a.width == b.width && a.height == b.height && a.pixels == b.pixels;
}

std::string repo_dir() {
    return path_join(re::executable_dir(), "../..");
}

}  // namespace

SACRED_TEST(mods_image_tga) {
    const Image img = test_image(7, 5);
    const std::vector<uint8_t> raw = encode_tga(img, false), rle = encode_tga(img, true);
    check(same(decode_tga({raw.data(), raw.size()}), img), "TGA ungepackt 32 Bit: Rundreise gleich");
    check(same(decode_tga({rle.data(), rle.size()}), img), "TGA RLE 32 Bit: Rundreise gleich");
    check(rle.size() < raw.size(), "RLE packt den Lauf");

    // 24 Bit, erste Zeile unten (Beschreibung 0): unten blau, grün; oben rot, weiß.
    std::vector<uint8_t> t(18, 0);
    t[2] = 2;
    t[12] = 2;
    t[14] = 2;
    t[16] = 24;
    const uint8_t px[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255};
    t.insert(t.end(), px, px + sizeof(px));
    const Image b = decode_tga({t.data(), t.size()});
    check(b.width == 2 && b.height == 2 && b.at(0, 0) == 0xffff0000u && b.at(1, 0) == 0xffffffffu &&
              b.at(0, 1) == 0xff0000ffu && b.at(1, 1) == 0xff00ff00u,
          "TGA 24 Bit von unten nach oben richtig gedreht, deckend");

    // Grau RLE (Typ 11): ein Lauf zu zwei Pixeln Wert 128, dann roh ein Pixel 7.
    std::vector<uint8_t> g(18, 0);
    g[2] = 11;
    g[12] = 3;
    g[14] = 1;
    g[16] = 8;
    g[17] = 0x20;
    const uint8_t gp[] = {0x81, 128, 0x00, 7};
    g.insert(g.end(), gp, gp + sizeof(gp));
    const Image gi = decode_tga({g.data(), g.size()});
    check(gi.width == 3 && gi.at(0, 0) == 0xff808080u && gi.at(1, 0) == 0xff808080u && gi.at(2, 0) == 0xff070707u,
          "TGA Graustufen RLE");

    // 32 Bit ohne Alpha-Angabe und Alpha überall 0: deckend.
    Image z(2, 1);
    z.at(0, 0) = 0x00112233u;
    z.at(1, 0) = 0x00445566u;
    std::vector<uint8_t> zt = encode_tga(z);
    zt[17] = 0x20;
    check(decode_tga({zt.data(), zt.size()}).at(1, 0) == 0xff445566u, "TGA 32 Bit ohne Alpha-Bits gilt als deckend");

    bool threw = false;
    try {
        std::vector<uint8_t> cut(raw.begin(), raw.begin() + 40);
        decode_tga({cut.data(), cut.size()});
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "abgeschnittenes TGA wirft");
}

static void check_png_row_filters() {
    // Two pixels per row. The former writer used filters 0 through 4 in this order.
    const std::vector<uint8_t> filtered = {
        0, 10, 20, 30, 40, 50, 60, 70, 80,  // None
        1, 12, 24, 36, 48, 48, 48, 48, 48,  // Sub
        2, 3,  6,  9,  12, 15, 18, 21, 24,  // Up
        3, 13, 25, 38, 50, 53, 55, 58, 60,  // Average
        4, 5,  10, 15, 20, 25, 30, 35, 40,  // Paeth
    };
    const std::vector<uint8_t> legacy = png_from_rows({2, 5}, filtered);
    const Image decoded = decode_png({legacy.data(), legacy.size()});
    Image expected;
    expected.width = 2;
    expected.height = 5;
    expected.pixels = {
        0x280a141eu, 0x50323c46u, 0x300c1824u, 0x603c4854u, 0x3c0f1e2du,
        0x784b5a69u, 0x5014283cu, 0xa064788cu, 0x6419324bu, 0xc87d96afu,
    };
    check(same(decoded, expected), "PNG decodes all five row filters");
    const std::vector<uint8_t> rewritten = encode_png(decoded);
    check(same(decode_png({rewritten.data(), rewritten.size()}), decoded),
          "Re-encoding the legacy PNG preserves pixels");
}

SACRED_TEST(mods_image_png) {
    const Image img = test_image(13, 9);
    const std::vector<uint8_t> png = encode_png(img);
    check(same(decode_png({png.data(), png.size()}), img), "PNG round trip preserves RGBA pixels");

    check_png_row_filters();

    // Farbtabelle 2 Bit mit tRNS: Index 0 durchsichtig.
    const std::vector<uint8_t> plte = {255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30};
    const std::vector<uint8_t> pal = make_png(
        5, 3, 2, 3, false, [](uint32_t x, uint32_t y) { return std::vector<uint32_t>{(x + y) % 4}; }, plte, {0});
    const Image pi = decode_png({pal.data(), pal.size()});
    check(pi.width == 5 && pi.at(0, 0) == 0x00ff0000u && pi.at(1, 0) == 0xff00ff00u && pi.at(3, 0) == 0xff0a141eu &&
              pi.at(4, 2) == 0xff0000ffu,
          "PNG Farbtabelle 2 Bit mit tRNS");

    // Grau 16 Bit mit Farbschlüssel: Wert 1000 ist durchsichtig.
    const std::vector<uint8_t> gray =
        make_png(3, 2, 16, 0, false, [](uint32_t x, uint32_t y) { return std::vector<uint32_t>{x * 1000 + y * 30000}; },
                 {}, {0x03, 0xE8});
    const Image gi = decode_png({gray.data(), gray.size()});
    check(gi.at(0, 0) == 0xff000000u && (gi.at(1, 0) >> 24) == 0 && gi.at(2, 1) == 0xff7d7d7du,
          "PNG Grau 16 Bit mit Farbschlüssel, auf 8 Bit gekürzt");

    // RGB 8 Bit mit Adam7.
    auto rgb = [](uint32_t x, uint32_t y) { return std::vector<uint32_t>{x * 20, y * 20, x + y}; };
    const std::vector<uint8_t> inter = make_png(9, 9, 8, 2, true, rgb);
    const Image ii = decode_png({inter.data(), inter.size()});
    bool ok = ii.width == 9 && ii.height == 9;
    for (uint32_t y = 0; ok && y < 9; ++y)
        for (uint32_t x = 0; x < 9; ++x)
            if (ii.at(int(x), int(y)) != (0xff000000u | (x * 20) << 16 | (y * 20) << 8 | (x + y))) ok = false;
    check(ok, "PNG RGB mit Adam7-Zeilensprung");

    // Grau mit Alpha.
    const std::vector<uint8_t> ga = make_png(
        2, 1, 8, 4, false, [](uint32_t x, uint32_t) { return std::vector<uint32_t>{x ? 200u : 50u, x ? 255u : 0u}; });
    const Image gai = decode_png({ga.data(), ga.size()});
    check(gai.at(0, 0) == 0x00323232u && gai.at(1, 0) == 0xffc8c8c8u, "PNG Grau mit Alpha");

    std::vector<uint8_t> bad = png;
    bad[40] ^= 0x55;
    bool threw = false;
    try {
        decode_png({bad.data(), bad.size()});
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "PNG mit falscher Prüfsumme wirft");

    const std::string dir = temp_dir("sacred_mods_img");
    write_bytes(path_join(dir, "a.png"), png);
    write_bytes(path_join(dir, "b.tga"), encode_tga(img, true));
    int w = 0, h = 0;
    check(image_file_size(path_join(dir, "a.png"), &w, &h) && w == 13 && h == 9, "Größe aus dem PNG-Kopf");
    check(image_file_size(path_join(dir, "b.tga"), &w, &h) && w == 13 && h == 9, "Größe aus dem TGA-Kopf");
    check(same(load_image_file(path_join(dir, "b.tga")), img), "load_image_file erkennt TGA am Inhalt");
    remove_tree(dir);
}

SACRED_TEST(mods_formats) {
    check(compare_versions("0.15", "0.15.0") == 0 && compare_versions("0.9", "0.15") < 0 &&
              compare_versions("1.0", "0.99") > 0 && compare_versions("0.15-beta", "0.15") == 0,
          "Versionsvergleich");
    const auto ini = parse_mod_ini("; Kommentar\n[mod]\nName = \"Mein Mod\"\nVERSION=1.2\nname=zweiter\n");
    check(ini.at("name") == "Mein Mod" && ini.at("version") == "1.2",
          "mod.ini: Anführungszeichen, erster Treffer gilt");
    std::vector<std::string> errors;
    const auto texts = parse_mod_texts("\xEF\xBB\xBF# x\nUI_OK = Jawohl\n1043=Zeile\\nzwei\nkaputt\n", &errors);
    check(texts.size() == 2 && texts[0].first == "UI_OK" && texts[0].second == "Jawohl" &&
              texts[1].second == "Zeile\nzwei" && errors.size() == 1,
          "Textdatei: BOM, Escapes, Fehlerzeile gemeldet");
    const auto csv =
        parse_csv("# Kommentar\nid;name;damage_min_0\n7901;\"Schwert; scharf\";40\n\n7902;\"Sag \"\"hallo\"\"\";\n");
    check(csv.size() == 3 && csv[1][1] == "Schwert; scharf" && csv[2][1] == "Sag \"hallo\"" && csv[2][2].empty(),
          "CSV mit Semikolon, Anführungszeichen und leerer Zelle");
    int64_t v = 0;
    check(parse_mod_int("0x1F", &v) && v == 31 && parse_mod_int("-5", &v) && v == -5 && !parse_mod_int("12a", &v),
          "Zahlen dezimal und hex");

    // Tabellenfelder.
    uint8_t rec[258] = {};
    TableField f;
    std::string err;
    check(resolve_table_field("Weapon", "damage_min_0", sizeof(rec), &f, &err) && f.offset == 0x9C &&
              f.type == FieldType::U16,
          "Weapon damage_min_0 liegt bei 0x9C");
    check(write_table_field(rec, f, "300", &err) && rec[0x9C] == 0x2C && rec[0x9D] == 1, "u16 geschrieben");
    check(!write_table_field(rec, f, "70000", &err), "u16 außerhalb des Bereichs abgelehnt");
    check(resolve_table_field("Weapon", "I16@0x30", sizeof(rec), &f, &err) && f.offset == 0x30 &&
              write_table_field(rec, f, "-2", &err) && rec[0x30] == 0xFE && rec[0x31] == 0xFF,
          "Form <typ>@<offset>");
    check(!resolve_table_field("Weapon", "gibtsnicht", sizeof(rec), &f, &err), "unbekannte Spalte abgelehnt");
    check(resolve_table_field("Creature", "damping_2_4", 86, &f, &err) && f.offset == 0x42 + 14,
          "Creature damping_2_4");
    check(resolve_table_field("Items", "name", 128, &f, &err) && write_table_field(rec, f, "Neu", &err) &&
              std::memcmp(rec + 0x37, "Neu", 4) == 0,
          "Items name als Text");
}

SACRED_TEST(mods_load_order_and_conflicts) {
    const std::string base = temp_dir("sacred_mods_order");
    remove_tree(base);
    make_dirs(base);
    const std::string game = path_join(base, "game"), mods = path_join(base, "mods");
    write_text(path_join(game, "bin/Balance.bin"), "orig");
    const std::string a = path_join(mods, "mod_a"), b = path_join(mods, "mod_b"), c = path_join(mods, "mod_c");
    write_text(path_join(a, "mod.ini"),
               "name=Mod A\nversion=1.0\nauthor=Tester\ndescription=Erster\nmin_engine=0.15\n");
    write_text(path_join(b, "mod.ini"), "[mod]\nName=Mod B\nAutor=Jemand\n");
    write_text(path_join(c, "mod.ini"), "name=Mod C\nmin_engine=99.0\n");
    const Image img = test_image(4, 4);
    write_bytes(path_join(a, "textures/FOO.png"), encode_png(img));
    write_bytes(path_join(b, "textures/foo.tga"), encode_tga(img));
    write_bytes(path_join(b, "textures/BAR.tga"), encode_tga(img));
    write_bytes(path_join(a, "textures/BAZ.tga"), encode_tga(img));
    write_bytes(path_join(a, "textures/BAZ.png"), encode_png(img));
    write_text(path_join(a, "text/us.txt"), "UI_OK=von A\n1043=Optionen A\n");
    write_text(path_join(b, "text/us.txt"), "ui_ok=von B\nUI_CANCEL=Abbruch B\n");
    write_text(path_join(a, "tables/Weapon.csv"), "id,damage_min_0,name\n7901,40,\n");
    write_text(path_join(b, "tables/weapon.csv"), "id;damage_min_0;damage_max_0\n7901;10;50\n");
    write_text(path_join(a, "bin/Balance.bin"), "a");
    write_text(path_join(b, "bin/Balance.bin"), "b");
    write_text(path_join(b, "sounds\\12.wav"), "x");
    write_text(path_join(b, "models/Held.grn"), "x");
    write_text(path_join(mods, "load_order.txt"), "# oben gewinnt\nmod_a\n\nfehlt\nmod_b\nmod_c\nmod_a\n");

    {
        Vfs vfs(game, mods);
        const ModSet& m = vfs.mods();
        check(m.mods().size() == 2 && m.mods()[0].name == "Mod A" && m.mods()[1].name == "Mod B",
              "zwei Mods aktiv in Reihenfolge der Datei, Namen aus mod.ini");
        check(m.mods()[0].version == "1.0" && m.mods()[0].author == "Tester" && m.mods()[0].description == "Erster" &&
                  m.mods()[1].author == "Jemand",
              "mod.ini: Version, Autor (auch deutsch \"Autor\"), Beschreibung");
        check(m.skipped().size() == 3 && contains(m.skipped(), "fehlt: Ordner fehlt") &&
                  contains(m.skipped(), "braucht Engine 99.0") && contains(m.skipped(), "doppelt"),
              "übersprungen: fehlender Ordner, zu neue Mindestversion, doppelte Zeile");
        check(vfs.roots().size() == 3, "Wurzeln: zwei Mods und das Spielverzeichnis");
        check(read_file(vfs.require("bin/Balance.bin")) == std::vector<uint8_t>{'a'},
              "ganze Datei: oberster Mod gewinnt");
        const ModFile* foo = m.texture("FOO.TGA");
        check(foo && foo->mod == 0 && foo->path.find("FOO.png") != std::string::npos, "Textur FOO: Mod A gewinnt");
        check(m.texture("bar.tga") && m.texture("BAR.444"), "Textur nach Namen ohne Endung, Groß/klein egal");
        check(m.texture("BAZ.TGA") && m.texture("BAZ.TGA")->path.find(".png") != std::string::npos,
              "PNG vor TGA im selben Mod");
        check(m.texture("FEHLT.TGA") == nullptr, "fehlende Textur: kein Ersatz");
        bool mp3 = true;
        check(m.sound(12, &mp3) && !mp3 && m.model("HELD.GRN") && m.model("held"), "Ton und Modell gefunden");
        const std::vector<ModText> t = m.texts("US");
        std::string ok_text, cancel;
        for (const ModText& e : t) {
            if (e.key == "UI_OK") ok_text = e.text;
            if (e.key == "UI_CANCEL") cancel = e.text;
        }
        check(t.size() == 3 && ok_text == "von A" && cancel == "Abbruch B",
              "Texte zusammengeführt, Mod A gewinnt bei UI_OK");
        const std::vector<ModTableRow> rows = m.table("Weapon");
        std::string dmin, dmax;
        for (const ModTableCell& cell : rows.empty() ? std::vector<ModTableCell>() : rows[0].cells) {
            if (cell.column == "damage_min_0") dmin = cell.value;
            if (cell.column == "damage_max_0") dmax = cell.value;
        }
        check(rows.size() == 1 && rows[0].id == 7901 && dmin == "40" && dmax == "50",
              "Tabellenzellen je Spalte zusammengeführt (Mod A min, Mod B max)");
        const std::vector<std::string>& cf = m.conflicts();
        check(contains(cf, "textures/FOO: \"Mod A\" gewinnt vor \"Mod B\""), "Konflikt Textur gemeldet");
        check(contains(cf, "text/us: ui_ok: \"Mod A\" gewinnt vor \"Mod B\""), "Konflikt Text gemeldet");
        check(contains(cf, "tables/weapon 7901.damage_min_0"), "Konflikt Tabellenzelle gemeldet");
        check(contains(cf, "bin/Balance.bin: \"Mod A\" gewinnt vor \"Mod B\""), "Konflikt ganze Datei gemeldet");
        check(cf.size() == 4, "genau vier Konflikte (" + std::to_string(cf.size()) + ")");
        check(active_mods()->mods().size() == 2, "Vfs macht seine Mods zu den aktiven");
        check(m.describe().find("2 Mods: 3 Texturen") == 0, "Zusammenfassung: " + m.describe());
    }
    // Absoluter Pfad in load_order.txt.
    write_text(path_join(mods, "load_order.txt"), b + "\n");
    {
        Vfs vfs(game, mods);
        check(vfs.mods().mods().size() == 1 && vfs.mods().mods()[0].name == "Mod B",
              "absoluter Pfad in load_order.txt");
    }
    Vfs none(game, "");
    check(active_mods()->empty(), "Vfs ohne Mods setzt ein leeres ModSet");
    remove_tree(base);
}

// Original-Modus: keine Überlagerung, auch wenn ein Mods-Ordner mit load_order.txt da ist (Playbook 11, 36).
SACRED_TEST(mods_original_mode_loads_nothing) {
    const std::string base = temp_dir("sacred_mods_original");
    remove_tree(base);
    make_dirs(base);
    const std::string game = path_join(base, "game"), mods = path_join(base, "mods"), a = path_join(mods, "mod_a");
    write_text(path_join(game, "bin\\Balance.bin"), "orig");
    write_text(path_join(a, "mod.ini"), "name=Mod A\n");
    write_text(path_join(a, "bin\\Balance.bin"), "mod");
    write_bytes(path_join(a, "textures\\FOO.png"), encode_png(test_image(4, 4)));
    write_text(path_join(a, "text\\us.txt"), "UI_OK=von A\n");
    write_text(path_join(mods, "load_order.txt"), "mod_a\n");

    {
        Vfs normal(game, mods, false);
        check(!normal.original_mode() && normal.mods().mods().size() == 1, "normaler Modus: der Mod ist geladen");
        check(read_file(normal.require("bin/Balance.bin")) == std::vector<uint8_t>{'m', 'o', 'd'} &&
                  normal.roots().size() == 2,
              "normaler Modus: die Datei des Mods überlagert das Spiel");
        check(active_mods()->texture("FOO.TGA") != nullptr && !active_mods()->texts("US").empty(),
              "normaler Modus: Textur und Text sind aktiv");
    }
    {
        Vfs original(game, mods, true);
        check(original.original_mode() && original.mods().empty() && original.mods().mods().empty(),
              "Original-Modus: kein Mod geladen");
        check(read_file(original.require("bin/Balance.bin")) == std::vector<uint8_t>{'o', 'r', 'i', 'g'} &&
                  original.roots().size() == 1 && original.roots()[0] == game,
              "Original-Modus: nur das Spielverzeichnis, die Datei ist die des Spiels");
        check(active_mods()->empty() && active_mods()->texture("FOO.TGA") == nullptr &&
                  active_mods()->texts("US").empty() && active_mods()->sound_ids().empty(),
              "Original-Modus: das aktive ModSet ist leer, ersetzt das vorher aktive");
        check(original.mods().roots().empty() && original.find_all("bin/Balance.bin").size() == 1,
              "Original-Modus: keine Wurzeln der Mods");
    }
    check(Vfs(game, mods).mods().mods().size() == 1, "ohne Angabe gilt der normale Modus");
    Vfs none(game, "");
    remove_tree(base);
}

// Ersatz in den Archiven der Spieldaten: Textur, Modell, Ton.
SACRED_TEST_DATA(mods_archive_entries) {
    const std::string base = temp_dir("sacred_mods_archive");
    remove_tree(base);
    const std::string mods = path_join(base, "mods"), mod = path_join(mods, "m");
    write_text(path_join(mods, "load_order.txt"), "m\n");
    Image sky(1024, 256);
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 1024; ++x) sky.at(x, y) = 0xff000000u | uint32_t(y) << 16 | uint32_t(x & 255);
    write_bytes(path_join(mod, "textures/UI_MAIN_SKY.png"), encode_png(sky));
    Image small(8, 4, 0x80ff00ffu);
    write_bytes(path_join(mod, "textures/GUI_OPTION1.tga"), encode_tga(small, true));

    // Modell: der zweite Eintrag von models.pak bekommt die Granny-Datei des ersten.
    std::string model0, model1;
    std::vector<uint8_t> grn0;
    {
        Vfs plain(game_dir, "");
        ModelPak mp(plain.require("PAK/models.pak"));
        int a = -1, b = -1;
        for (uint32_t i = 0; i < mp.model_count() && b < 0; ++i) {
            if (mp.entry(i).data_size == 0) continue;
            const std::string& n = mp.entry(i).name;
            const bool grn = n.size() > 4 && to_upper_ascii(n.substr(n.size() - 4)) == ".GRN";
            if (!grn) continue;
            if (a < 0)
                a = int(i);
            else if (n != mp.entry(uint32_t(a)).name)
                b = int(i);
        }
        model0 = mp.entry(uint32_t(a)).name;
        model1 = mp.entry(uint32_t(b)).name;
        grn0 = mp.read_grn(uint32_t(a));
    }
    std::string stem1 = model1.substr(0, model1.size() - 4);
    write_bytes(path_join(mod, "models\\" + stem1 + ".grn"), grn0);

    // Ton: 7015 (Wassertropfen im Menü) und ein leerer Platz.
    std::vector<int16_t> pcm(2205);
    for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = int16_t(8000 * std::sin(double(i) * 0.1));
    write_bytes(path_join(mod, "sounds\\7015.wav"), encode_wav(pcm.data(), pcm.size(), 1, 22050));
    write_bytes(path_join(mod, "sounds\\1.wav"), encode_wav(pcm.data(), 100, 1, 22050));

    Vfs vfs(game_dir, mods);
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    const int si = tex.find("UI_MAIN_SKY.TGA"), oi = tex.find("GUI_OPTION1.TGA");
    check(si >= 0 && tex.replaced(uint32_t(si)) && same(tex.decode(uint32_t(si)), sky),
          "texture.pak: UI_MAIN_SKY durch PNG ersetzt");
    check(oi >= 0 && tex.replaced(uint32_t(oi)) && tex.info(uint32_t(oi)).width == 8 &&
              tex.info(uint32_t(oi)).height == 4 && tex.info(uint32_t(oi)).format == kTexArgb8888 &&
              same(tex.decode(uint32_t(oi)), small),
          "texture.pak: GUI_OPTION1 durch kleineres TGA ersetzt, info() nennt dessen Größe");
    const int other = tex.find("GUI_OPTION2.TGA");
    check(other >= 0 && !tex.replaced(uint32_t(other)) && tex.decode(uint32_t(other)).width == 256,
          "andere Einträge unverändert");

    ModelPak mp(vfs.require("PAK/models.pak"));
    const int mi = mp.find(model1);
    check(mi >= 0 && mp.replaced(uint32_t(mi)) && mp.read_grn(uint32_t(mi)) == grn0,
          "models.pak: " + model1 + " ersetzt");
    const std::vector<uint8_t> g = mp.read_grn(uint32_t(mi));
    bool parsed = false;
    try {
        parse_grn({g.data(), g.size()});
        parsed = true;
    } catch (const std::exception&) {
        parsed = false;
    }
    check(parsed, "ersetztes Modell lässt sich als Granny lesen");
    check(!mp.replaced(uint32_t(mp.find(model0))), "erstes Modell unverändert");

    SoundPak sp(vfs.require("PAK/sound.pak"));
    check(sp.replaced(7015) && sp.kind(7015) == SoundKind::Wave, "sound.pak: 7015 ersetzt");
    const std::shared_ptr<SoundClip> clip = sp.decode(7015);
    check(clip && clip->rate == 22050 && clip->frames() == pcm.size() && clip->samples[10] == pcm[10],
          "ersetzter Ton dekodiert");
    check(sp.kind(1) == SoundKind::Wave && !sp.ids().empty() && sp.ids()[0] == 1, "leerer Platz 1 bekommt einen Ton");

    Vfs none(game_dir, "");
    remove_tree(base);
}

// Texte und Tabellenzeilen über die Leser von gamedata.
SACRED_TEST_DATA(mods_text_and_tables) {
    const std::string base = temp_dir("sacred_mods_data");
    remove_tree(base);
    const std::string mods = path_join(base, "mods"), mod = path_join(mods, "m");
    write_text(path_join(mods, "load_order.txt"), "m\n");
    write_text(path_join(mod, "text/us.txt"),
               "1043=Optionen (Mod)\nUI_MAINMENU_CAMPAIGN_SACRED=Kampagne mit \xC3\x9Cmlaut\nMOD_NEUER_TEXT=ganz "
               "neu\n0x7FFFFFF0=roh\n");
    write_text(path_join(mod, "text/de.txt"), "1043=gilt nicht\n");
    write_text(path_join(mod, "tables/Weapon.csv"),
               "id,damage_min_0,damage_max_0,name,u8@0x1e,unbekannt\n7901,40,48,Modklinge,,1\n99999,1\n");
    write_text(path_join(mod, "tables/Creature.csv"),
               "id;speed_walk;base_0\n" + std::string("CREATURE_ID") + ";333;77\n");
    write_text(path_join(mod, "tables/Items.csv"), "id,hit_size,name\n7901,77,MODITEM\n");

    // Eine echte Kreaturkennung.
    uint32_t cid = 0;
    uint16_t walk = 0;
    {
        Vfs plain(game_dir, "");
        const CreatureTable ct = CreatureTable::load(plain.require("PAK/Creature.pak"));
        cid = ct[3].id;
        walk = ct[3].speed_walk;
        const std::vector<uint8_t> raw = read_file(path_join(mod, "tables/Creature.csv"));
        std::string s(raw.begin(), raw.end());
        s.replace(s.find("CREATURE_ID"), 11, std::to_string(cid));
        write_text(path_join(mod, "tables/Creature.csv"), s);
    }

    Vfs vfs(game_dir, mods);
    const GameData gd = GameData::load(vfs);
    check(gd.texts.text_by_number(1043) == "Optionen (Mod)", "Text 1043 (Menü Optionen) ersetzt");
    check(gd.texts.text_by_name("UI_MAINMENU_CAMPAIGN_SACRED") == "Kampagne mit \xC3\x9Cmlaut",
          "Text nach Namen ersetzt, UTF-8 bleibt");
    check(gd.texts.text_by_name("MOD_NEUER_TEXT") == "ganz neu", "neuer Text angelegt");
    check(gd.texts.text(0x7FFFFFF0u) == "roh", "Text nach roher Kennung 0x...");
    check(gd.texts.text_by_name("UI_OK") == "OK" || !gd.texts.text_by_name("UI_OK").empty(), "andere Texte bleiben");
    bool sorted = true;
    for (size_t i = 1; i < gd.texts.entries().size(); ++i)
        if (gd.texts.entries()[i - 1].id >= gd.texts.entries()[i].id) sorted = false;
    check(sorted && gd.texts.size() == 23123 + 2, "Verzeichnis bleibt sortiert, zwei neue Einträge");

    const WeaponRecord* w = gd.weapons.find(7901);
    check(w && w->values.damage_min[0] == 40 && w->values.damage_max[0] == 48 && w->name == "Modklinge",
          "Weapon.pak 7901 (Klinge der Hast): Schaden 40-48, Name");
    check(w && w->raw[0x9C] == 40, "Rohsatz passt zu den Feldern");
    const CreatureRecord* c = gd.creatures.find(cid);
    check(c && c->speed_walk == 333 && c->base[0] == 77 && walk != 333, "Creature.pak: Gehtempo und Stärke ersetzt");
    check(gd.items[7901].hit_size() == 77 && gd.items[7901].name() == "MODITEM",
          "Items.pak 7901 nach Vererbung ersetzt");

    Vfs plain(game_dir, "");
    const GameData orig = GameData::load(plain);
    check(orig.weapons.find(7901)->values.damage_min[0] == 21 && orig.texts.text_by_number(1043) == "Options",
          "ohne Mods wieder die Originalwerte");
    remove_tree(base);
}

// Assembler: Rundreise über alle Funktionen eines Baums, dann Ersatz und neue Funktion über einen Mod.
SACRED_TEST_DATA(mods_netscript) {
    using namespace sacred::script;
    Vfs plain(game_dir, "");
    const ScriptTree tree = ScriptTree::load(plain, "bin/NetScript");
    size_t same_count = 0, skipped = 0, differ = 0;
    std::string first_diff;
    for (size_t i = 1; i < tree.vectoren().functions.size(); ++i) {
        const std::string text = disassemble_function(tree, int(i));
        if (text.find('!') != std::string::npos || text.find("roh[") != std::string::npos ||
            text.find("Rest ") != std::string::npos) {
            ++skipped;
            continue;
        }
        const AsmResult r = assemble(text);
        const ByteView code = tree.function_code(int(i));
        if (r.functions.size() == 1 && r.functions[0].ok &&
            std::equal(r.functions[0].code.begin(), r.functions[0].code.end(), code.data, code.data + code.size)) {
            ++same_count;
        } else {
            ++differ;
            if (first_diff.empty())
                first_diff = tree.vectoren().functions[i].name + (r.errors.empty() ? "" : ": " + r.errors[0]);
        }
    }
    std::printf("NetScript-Rundreise: %zu gleich, %zu übersprungen, %zu verschieden\n", same_count, skipped, differ);
    check(differ == 0 && same_count > 1000, "Disassembler-Ausgabe wird bytegleich zurückübersetzt" +
                                                (first_diff.empty() ? std::string() : " (zuerst " + first_diff + ")"));

    std::vector<uint8_t> rec;
    std::string err;
    check(!assemble_record("SetVar 01:\"X\" 0B", rec, &err) && !err.empty(), "Fehler: Wert fehlt");
    check(!assemble_record("GibtsNicht 01:\"X\"", rec, &err), "Fehler: unbekannter Typ");
    check(!assemble_record("IF 48:-1,\"X\" 01:\"Y\"", rec, &err), "Fehler: negativer Ausdruck vor weiterem Operanden");
    rec.clear();
    check(assemble_record("DefPos 01:\"Ort\" 0B:10 0B:$\"Var\" 04:@\"Platz\" 04:(1,2,3)", rec, &err),
          "Positionen und Namen");
    Record parsed;
    decode_record({rec.data(), rec.size()}, 0, parsed);
    check(parsed.operands.size() == 5 && parsed.operands[2].named && parsed.operands[2].s == "Var" &&
              parsed.operands[3].named && parsed.operands[4].v[2] == 3 && !parsed.truncated && !parsed.error_tag,
          "Leser liest den übersetzten Datensatz zurück");

    // Mod: eine Funktion mit Quest ersetzen, eine neue anlegen; zweiter Mod streitet um die neue.
    int qi = -1;
    for (size_t i = 1; i < tree.vectoren().functions.size(); ++i)
        if (tree.vectoren().functions[i].quest > 0) {
            qi = int(i);
            break;
        }
    const FunctionBlock orig = tree.vectoren().functions[size_t(qi)];
    const std::string base = temp_dir("sacred_mods_script");
    remove_tree(base);
    const std::string mods = path_join(base, "mods");
    write_text(path_join(mods, "load_order.txt"), "oben\nunten\n");
    write_text(path_join(mods, "oben\\netscript\\bin\\NetScript\\a.nsa"),
               "; Ersatz\nfunktion \"" + orig.name +
                   "\"\n  SetVar 01:\"ModVar\" 0B:7\nende\n"
                   "funktion \"ModNeu\" region=3\n  IncVar 01:\"ModVar\" 0B:1\nende\n");
    write_text(path_join(mods, "unten\\netscript\\bin\\NetScript\\b.nsa"),
               "funktion \"ModNeu\"\n  SetVar 01:\"Verlierer\" 0B:1\nende\nfunktion \"Kaputt\"\n  SetVar 01:\n");
    Vfs vfs(game_dir, mods);
    const ScriptTree mt = ScriptTree::load(vfs, "bin/NetScript");
    const int ri = mt.vectoren().find_function(orig.name);
    std::vector<uint8_t> want;
    assemble_record("SetVar 01:\"ModVar\" 0B:7", want, &err);
    const ByteView rc = mt.function_code(ri);
    check(ri == qi && rc.size == want.size() && std::memcmp(rc.data, want.data(), want.size()) == 0 &&
              mt.vectoren().functions[size_t(ri)].quest == orig.quest,
          "Funktion " + orig.name + " ersetzt, Index und Quest bleiben");
    const int ni = mt.vectoren().find_function("modneu");
    std::vector<uint8_t> want2;
    assemble_record("IncVar 01:\"ModVar\" 0B:1", want2, &err);
    check(ni == int(tree.vectoren().functions.size()) && mt.function_code(ni).size == want2.size() &&
              std::memcmp(mt.function_code(ni).data, want2.data(), want2.size()) == 0 &&
              mt.vectoren().functions[size_t(ni)].region == 3,
          "neue Funktion angehängt, oberer Mod gewinnt");
    check(mt.vectoren().find_function("Kaputt") < 0, "fehlerhafte Funktion bleibt weg");
    check(mt.function_code(1).size == tree.function_code(1).size, "andere Funktionen unverändert");
    const ScriptTree byDir = ScriptTree::load_dir(path_join(game_dir, "bin/NetScript"));
    check(byDir.vectoren().find_function("ModNeu") > 0, "load_dir mit vollem Pfad bekommt die Mod-Funktionen auch");
    Vfs none(game_dir, "");
    remove_tree(base);
}

// Der Beispiel-Mod im Repository.
SACRED_TEST_DATA(mods_example) {
    const std::string mods = path_join(repo_dir(), "mods-example");
    check(file_exists(path_join(mods, "load_order.txt")), "mods-example/load_order.txt vorhanden");
    Vfs vfs(game_dir, mods);
    const ModSet& m = vfs.mods();
    check(m.mods().size() == 2 && m.conflicts().empty(), "beide Beispiel-Mods (Daten, Lua) aktiv, ohne Konflikte");
    if (m.mods().empty()) return;
    const ModInfo& info = m.mods()[0];
    check(info.has_ini && !info.name.empty() && !info.version.empty() && !info.author.empty() &&
              !info.description.empty() && compare_versions(info.min_engine, kEngineVersion) <= 0,
          "mod.ini vollständig: " + info.name + " " + info.version);
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    const int si = tex.find("UI_MAIN_SKY.TGA");
    const Image sky = si >= 0 ? tex.decode(uint32_t(si)) : Image();
    check(si >= 0 && tex.replaced(uint32_t(si)) && sky.width == 1024 && sky.height == 256,
          "Himmel des Hauptmenüs ersetzt, 1024x256");
    const GameData gd = GameData::load(vfs);
    check(gd.texts.text_by_name("UI_MAINMENU_CAMPAIGN_SACRED") != "Ancaria Campaign" &&
              !gd.texts.text_by_name("UI_MAINMENU_CAMPAIGN_SACRED").empty(),
          "Menüeintrag ersetzt: " + gd.texts.text_by_name("UI_MAINMENU_CAMPAIGN_SACRED"));
    const WeaponRecord* w = gd.weapons.find(7901);
    check(w && w->values.damage_min[0] > 21,
          "Klinge der Hast (7901) mit mehr Schaden: " +
              (w ? std::to_string(w->values.damage_min[0]) + "-" + std::to_string(w->values.damage_max[0])
                 : std::string("fehlt")));
    Vfs none(game_dir, "");
}
