// Leser gegen die echten Spieldaten (GOG 2.28): alle PAK-Köpfe, alle Texturen.
// Erwartete Zahlen aus openheilig formats/pak-containers.md und OpenSacred docs/02 §2, hier nachgeprüft.
#include <chrono>
#include <cstdio>
#include <map>
#include <string>

#include "assets/pak.h"
#include "assets/texture.h"
#include "check.h"
#include "core/file.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct PakExpect {
    const char* path;
    const char* magic;
    int version;
    uint32_t count;
    size_t stride;  // nur ohne Verzeichnis, sonst 0
};

// weapon.pak: 322 = zwei parallele Tabellen 258 + 64 Byte (pak-containers.md, "Three corrections").
const PakExpect kPaks[] = {
    {"PAK/texture.pak", "TEX", 3, 25535, 0},     {"PAK/texture03.pak", "TEX", 3, 3, 0},
    {"PAK/models.pak", "MDL", 3, 4993, 0},       {"PAK/models03.pak", "MDL", 3, 4, 0},
    {"PAK/tiles.pak", "ISO", 3, 90132, 0},       {"PAK/Items.pak", "ITM", 5, 32768, 0},
    {"PAK/sndProfiles.pak", "SPF", 1, 8192, 0},  {"PAK/sound.pak", "SND", 1, 50000, 0},
    {"PAK/mixed.pak", "MIX", 0, 32096, 0},       {"PAK/Creature.pak", "CIF", 0, 474, 86},
    {"PAK/Weapon.pak", "WPN", 8, 4883, 322},     {"PAK/MOTIONS.PAK", "MHP", 1, 3423, 198},
    {"World/sectors.keyx", "WLK", 5, 6050, 768}, {"World/Static.PAK", "OBJ", 1, 1038014, 0},
    {"World/Floor.PAK", "OBJ", 1, 6713136, 0},
};

}  // namespace

SACRED_TEST_DATA(assets_pak_headers) {
    for (const PakExpect& e : kPaks) {
        const std::string p = path_join(game_dir, e.path);
        PakFile pak(p);
        char buf[256];
        std::snprintf(buf, sizeof(buf), "%s: %s v%d, %u Einträge", e.path, pak.magic().c_str(), pak.version(),
                      pak.count());
        check(pak.magic() == e.magic && pak.version() == e.version && pak.count() == e.count, buf);
        if (e.stride) {
            check(!pak.has_index() && pak.fixed_stride() == e.stride &&
                      PakFile::kHeaderSize + uint64_t(pak.count()) * e.stride == pak.file_size(),
                  std::string(e.path) + ": Datensätze fester Länge " + std::to_string(e.stride) + " füllen die Datei");
        } else {
            // Jeder belegte Eintrag liegt hinter dem Verzeichnis und in der Datei.
            const uint64_t index_end = PakFile::kHeaderSize + uint64_t(pak.count()) * 12;
            uint32_t bad = 0, used = 0;
            for (const PakEntry& en : pak.entries()) {
                if (en.offset == 0) continue;
                ++used;
                if (en.offset < index_end || en.offset > pak.file_size()) ++bad;
            }
            check(bad == 0, std::string(e.path) + ": " + std::to_string(used) + " belegte Einträge, alle in der Datei");
        }
    }
}

SACRED_TEST_DATA(assets_textures_all) {
    const auto t0 = std::chrono::steady_clock::now();
    uint32_t total = 0, decoded = 0, empty = 0, failed = 0;
    std::map<int, uint32_t> formats;
    uint64_t texels = 0;
    for (const char* name : {"PAK/texture.pak", "PAK/texture03.pak"}) {
        TextureArchive tex(path_join(game_dir, name));
        for (uint32_t i = 0; i < tex.count(); ++i) {
            const TextureInfo& t = tex.info(i);
            ++total;
            ++formats[t.format];
            try {
                Image img = tex.decode(i);
                if (img.empty()) {
                    ++empty;
                } else {
                    ++decoded;
                    texels += img.pixels.size();
                }
            } catch (const std::exception& ex) {
                if (failed < 5) std::printf("     Textur %u (%s): %s\n", i, t.name.c_str(), ex.what());
                ++failed;
            }
        }
        if (std::string(name) == "PAK/texture.pak") {
            check(tex.find("cab.tga") < 0, "CAB.TGA steht nicht in texture.pak");
            // Eintrag 0 ist leer (Offset 0), Index 0 heißt "keine Textur"; Eintrag 1 ist AJ_TEST.TGA.
            check(tex.pak().entry(0).offset == 0 && tex.info(0).name.empty(), "Eintrag 0 ist leer");
            check(tex.info(1).name == "AJ_TEST.TGA" && tex.info(1).width == 256,
                  "Eintrag 1 ist AJ_TEST.TGA, 256 breit");
        } else {
            check(tex.find("cab.tga") >= 0 && tex.find("KROMBACHER.TGA") >= 0,
                  "texture03.pak enthält CAB.TGA und KROMBACHER.TGA");
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     %u Texturen: Format 4 %u, Format 6 %u, Format 0 %u; %.1f Mio. Texel in %.1f s\n", total,
                formats[4], formats[6], formats[0], double(texels) / 1e6, secs);
    check(failed == 0, "alle Texturen entpackt (" + std::to_string(decoded) + " Bilder, " + std::to_string(empty) +
                           " leer, " + std::to_string(failed) + " Fehler)");
    // OpenSacred docs/02 §3.1: 25.307 x Format 4, 227 x Format 6, 1 x leer (texture.pak), dazu 3 in texture03.pak.
    check(formats[4] + formats[6] + formats[0] == 25538, "25.538 Texturen in beiden Archiven");
    check(formats[6] == 227, "227 Texturen im Format 6 (A8R8G8B8)");
}
