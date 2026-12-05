// Welt (Meilenstein 2) gegen die echten Spieldaten (GOG 2.28): alle 6.050 Sektoren entpackt und zerlegt, alle
// Ketten der Static- und Floor-Datensätze, alle Kacheln, alle mixed-Sprites, die Zeichenlisten des Startsektors
// und ein Bild. Erwartete Zahlen aus OpenSacred docs/02 (Abschnitt je Prüfung genannt) und openheilig
// formats/world-sectors.md, hier nachgezählt; was abweicht, steht in docs/module-world.md.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "world/raster.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string num(uint64_t v) { return std::to_string(v); }

double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

// Ohne Spieldaten: ein Raster aus Rauten wie im Gelände deckt jedes Pixel im Inneren genau einmal.
SACRED_TEST(world_raster_diamonds) {
    const int w = 640, h = 300;
    Image tex(4, 4, 0xFFFFFFFFu);
    std::vector<int> count(size_t(w) * h, 0);
    RasterState st;
    st.texture = &tex;
    for (int cy = 0; cy < 6; ++cy) {
        for (int cx = 0; cx < 6; ++cx) {
            Image one(w, h, 0);
            const float mx = 320.0f + 48.0f * float(cx - cy), my = 20.0f + 24.0f * float(cx + cy);
            // Eckhöhen wie benachbarte Zellen sie teilen: Höhe an Gitterpunkt (gx, gy) = 3 * gx - 2 * gy.
            auto hgt = [](int gx, int gy) { return float(3 * gx - 2 * gy); };
            RasterVertex l, t, r, b;
            l.x = mx - 48; l.y = my - hgt(cx, cy + 1);
            t.x = mx;      t.y = my - 24 - hgt(cx, cy);
            r.x = mx + 48; r.y = my - hgt(cx + 1, cy);
            b.x = mx;      b.y = my + 24 - hgt(cx + 1, cy + 1);
            raster_strip(one, l, t, b, r, st);
            for (size_t i = 0; i < one.pixels.size(); ++i)
                if (one.pixels[i]) ++count[i];
        }
    }
    int doubles = 0, holes = 0;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const int c = count[size_t(y) * w + size_t(x)];
            if (c > 1) ++doubles;
            // Loch: unbedeckt, aber links und rechts bedeckt (inmitten der Fläche)
            if (c == 0 && count[size_t(y) * w + size_t(x) - 1] && count[size_t(y) * w + size_t(x) + 1] &&
                count[size_t(y - 1) * w + size_t(x)] && count[size_t(y + 1) * w + size_t(x)])
                ++holes;
        }
    check(doubles == 0 && holes == 0, "36 Rauten mit geteilten Eckhöhen: " + num(doubles) + " doppelte Pixel, " +
                                          num(holes) + " Löcher");
}

// Alle vier Archive mit Datensätzen fester Länge: das Verzeichnis zählt sie lückenlos auf (record_file.h).
SACRED_TEST_DATA(world_records_contiguous) {
    struct Expect {
        const char* path;
        const char* magic;
        size_t stride;
        uint32_t count;
        uint32_t type;  // Verzeichnistyp aller Einträge, 0 = nicht geprüft
    };
    // Zahlen und Typen: OpenSacred docs/02 §2 und §5.5 (Static 134, Floor 135), tiles.pak Typ 66 belegt.
    const Expect kExpect[] = {{"World/Static.PAK", "OBJ", 64, 1038014, 134},
                              {"World/Floor.PAK", "OBJ", 16, 6713136, 135},
                              {"PAK/tiles.pak", "ISO", 64, 90132, 66},
                              {"PAK/Items.pak", "ITM", 128, 32768, 0}};
    for (const Expect& e : kExpect) {
        RecordFile f(path_join(game_dir, e.path), e.magic, e.stride);
        uint32_t bad = 0, bad_type = 0;
        for (uint32_t first = 0; first < f.count(); first += 65536) {
            const uint32_t n = (std::min)(65536u, f.count() - first);
            std::vector<uint8_t> d = f.read_directory(first, n);
            ByteView v(d.data(), d.size());
            for (uint32_t i = 0; i < n; ++i) {
                if (v.read<uint32_t>(size_t(i) * 12 + 4) != f.data_offset() + uint64_t(first + i) * e.stride ||
                    v.read<uint32_t>(size_t(i) * 12 + 8) != e.stride)
                    ++bad;
                if (e.type && v.read<uint32_t>(size_t(i) * 12) != e.type) ++bad_type;
            }
        }
        check(f.count() == e.count && bad == 0 && bad_type == 0,
              std::string(e.path) + ": " + num(f.count()) + " Datensätze zu " + num(e.stride) +
                  " Byte lückenlos hinter dem Verzeichnis (" + num(bad) + " Abweichungen, " + num(bad_type) +
                  " fremde Typen)");
    }
}

// Alle Sektoren und alle Ketten (OpenSacred docs/02 §5.1, §5.2, §5.5).
SACRED_TEST_DATA(world_sectors_all) {
    const auto t0 = std::chrono::steady_clock::now();
    const std::string world = path_join(game_dir, "World");
    SectorArchive sectors(path_join(world, "sectors.keyx"), path_join(world, "sectors.wldx"));
    StaticArchive statics(path_join(world, "Static.PAK"));
    FloorArchive floors(path_join(world, "Floor.PAK"));
    const uint32_t tile_count = 90132;

    check(sectors.count() == 6050 && sectors.header_field(1) == 100 && sectors.header_field(2) == 100 &&
              sectors.header_field(3) == -18432 && sectors.header_field(4) == 112152,
          "sectors.keyx: 6.050 Sektoren, Kopf 6050, 100, 100, -18432, 112152 (docs/02 §2)");
    std::set<int> positions;
    for (uint32_t i = 0; i < sectors.count(); ++i) positions.insert(sectors.key(i).y * 100 + sectors.key(i).x);
    check(positions.size() == 6050, "jeder Sektorindex y * 100 + x kommt einmal vor");
    const SectorKey* start = sectors.find(50, 39);
    check(start && start->id == 2579, "Startsektor 50,39 hat die Kennung 2579 (docs/02 §5.1)");

    std::vector<uint8_t> static_seen(statics.count(), 0), floor_seen(floors.count(), 0);
    uint64_t cells = 0, flat = 0, bad_tile = 0, bad_link = 0, dynamic = 0, high_flags = 0, bad_names = 0;
    uint64_t corner_pairs = 0, corner_mismatch = 0, edge_mismatch = 0;
    uint64_t building_cells = 0, anchor_found = 0, anchor_other_sector = 0;
    uint64_t layers = 0, layer_sectors = 0, bad_layers = 0, bad_tail = 0, inflate_fail = 0;
    uint64_t floor_links = 0, floor_double = 0, static_links = 0, static_double = 0;
    uint64_t parents = 0, children = 0, from_layers = 0, nature_counts[16] = {};
    uint64_t placed = 0, placed_sprite = 0, placed_mini = 0;
    ItemTypes items(path_join(game_dir, "PAK/Items.pak"));
    // source: 0 Kette einer Bodenzelle, 1 Kette einer Lagenzelle, 2 Kette eines Kindes (Stockwerk)
    auto walk_statics = [&](uint32_t head, int source) {
        for (uint32_t s = head, guard = 0; s != 0 && s != kNoLink && guard < 100000; ++guard) {
            if (s >= statics.count()) {
                ++bad_link;
                break;
            }
            if (static_seen[s]++) {
                ++static_double;
                break;
            }
            ++static_links;
            if (source == 2) ++children;
            if (source == 1) ++from_layers;
            const StaticObject o = statics.get(s);
            if (source != 1) {
                ++placed;
                if (o.flags & kStaticMiniature) ++placed_mini;
                else if (items.type(o.type).sprite) ++placed_sprite;
            }
            if (o.index != s) ++bad_link;
            s = o.next;
        }
    };
    for (uint32_t i = 0; i < sectors.count(); ++i) {
        const SectorKey& key = sectors.key(i);
        Sector sec;
        try {
            sec = sectors.load(key);
        } catch (const std::exception& e) {
            if (inflate_fail < 5) std::printf("     Sektor %d,%d: %s\n", key.x, key.y, e.what());
            ++inflate_fail;
            continue;
        }
        if (sec.name != "Sector " + std::to_string(key.x) + "," + std::to_string(key.y)) ++bad_names;
        // Lagen: erster Kopf der Boden (Größe 0), die übrigen lückenlos hintereinander, danach 256 Byte.
        if (sec.layers.size() > 1) {
            ++layer_sectors;
            layers += sec.layers.size() - 1;
        }
        uint64_t expect_off = 0x20020 + uint64_t(sec.layers.size()) * 36;
        for (size_t l = 0; l < sec.layers.size(); ++l) {
            const SectorLayer& ly = sec.layers[l];
            if (l == 0) {
                if (ly.size != 0 || ly.x != uint32_t(key.x * 64) || ly.y != uint32_t(key.y * 64)) ++bad_layers;
                continue;
            }
            if (ly.offset != expect_off || ly.size != uint32_t(ly.width) * ly.height * 32 || ly.kind != 6) ++bad_layers;
            expect_off = uint64_t(ly.offset) + ly.size;
        }
        if (sec.raw.size() != expect_off + 256) ++bad_tail;
        for (int r = 0; r < 64; ++r) {
            for (int c = 0; c < 64; ++c) {
                const Cell& cell = sec.cell(c, r);
                ++cells;
                ++nature_counts[cell.ground >> 4];
                if (!cell.height[0] && !cell.height[1] && !cell.height[2] && !cell.height[3]) ++flat;
                if (cell.tile >= tile_count) ++bad_tile;
                if (cell.dynamic) ++dynamic;
                if (cell.flags > 7) ++high_flags;
                // Geteilte Ecken (docs/02 §5.3): unten(r,c) = links(r,c+1) = rechts(r+1,c) = oben(r+1,c+1);
                // also je Nachbar in x rechts = oben und unten = links, je Nachbar in y links = oben, unten = rechts.
                if (c < 63) {
                    const Cell& n = sec.cell(c + 1, r);  // Nachbar in x: teilt Kante rechts-unten
                    corner_pairs += 2;
                    const int m = (cell.height[2] != n.height[1]) + (cell.height[3] != n.height[0]);
                    corner_mismatch += uint64_t(m);
                    edge_mismatch += m ? 1 : 0;
                }
                if (r < 63) {
                    const Cell& n = sec.cell(c, r + 1);  // Nachbar in y: teilt Kante links-unten
                    corner_pairs += 2;
                    const int m = (cell.height[0] != n.height[1]) + (cell.height[3] != n.height[2]);
                    corner_mismatch += uint64_t(m);
                    edge_mismatch += m ? 1 : 0;
                }
                if (cell.flags & 1) {
                    ++building_cells;
                    const int ac = c + cell.anchor_dx, ar = r + cell.anchor_dy;
                    if (ac < 0 || ar < 0 || ac >= 64 || ar >= 64) {
                        ++anchor_other_sector;
                    } else {
                        for (uint32_t s = sec.cell(ac, ar).first_static, g = 0; s && s < statics.count() && g < 4096; ++g) {
                            const StaticObject o = statics.get(s);
                            if (o.flags & kStaticBuilding) {
                                ++anchor_found;
                                break;
                            }
                            s = o.next;
                        }
                    }
                }
                for (uint32_t f = cell.first_floor, guard = 0; f != 0 && guard < 100000; ++guard) {
                    if (f >= floors.count()) {
                        ++bad_link;
                        break;
                    }
                    if (floor_seen[f]++) {
                        ++floor_double;
                        break;
                    }
                    ++floor_links;
                    const FloorPatch p = floors.get(f);
                    if (p.index != f) ++bad_link;
                    f = p.next;
                }
                walk_statics(cell.first_static, 0);
            }
        }
        // Lagenzellen: ihre ersten Statics gehören auch zu den Ketten (docs/02 §5.2, "two cells' first static").
        for (size_t l = 1; l < sec.layers.size(); ++l) {
            const SectorLayer& ly = sec.layers[l];
            for (uint32_t k = 0; k < uint32_t(ly.width) * ly.height; ++k) {
                const Cell lc = parse_cell(sec.raw.data() + ly.offset + size_t(k) * 32);
                if (lc.first_static) walk_statics(lc.first_static, 1);
            }
        }
    }
    // Kinder (Stockwerke der Gebäude) hängen am Feld +0x17 ihrer Eltern, eigene Ketten über +0x1F.
    for (uint32_t s = 1; s < statics.count(); ++s) {
        if (!static_seen[s]) continue;
        const StaticObject o = statics.get(s);
        if (o.has_child()) {
            ++parents;
            walk_statics(o.first_child, 2);
        }
    }
    uint32_t static_orphans = 0, floor_orphans = 0;
    for (uint32_t s = 1; s < statics.count(); ++s) static_orphans += static_seen[s] ? 0 : 1;
    for (uint32_t f = 1; f < floors.count(); ++f) floor_orphans += floor_seen[f] ? 0 : 1;

    std::printf("     %.1f s; flache Zellen %.1f %%, geteilte Ecken verschieden %llu von %llu (%llu Kanten), "
                "Gebäudezellen %llu, Anker mit Gebäude %llu, Anker im Nachbarsektor %llu\n",
                seconds_since(t0), 100.0 * double(flat) / double(cells), (unsigned long long)corner_mismatch,
                (unsigned long long)corner_pairs, (unsigned long long)edge_mismatch,
                (unsigned long long)building_cells, (unsigned long long)anchor_found,
                (unsigned long long)anchor_other_sector);
    check(inflate_fail == 0, "alle 6.050 Sektoren entpackt auf ihre Größe aus keyx +0x108");
    check(cells == 24780800, "24.780.800 Zellen (docs/02 §5.2): " + num(cells));
    check(bad_names == 275, "275 Sektoren tragen einen fremden oder keinen Namen (docs/02 §5.2): " + num(bad_names));
    check(bad_tile == 0, "jede Zelle nennt eine Kachel unter 90.132");
    check(dynamic == 0, "+0x08 ist in jeder Zelle 0 (docs/02 §5.2)");
    check(high_flags == 0, "+0x1E setzt kein Bit über Bit 2 (docs/02 §5.2)");
    check(layers == 1870 && layer_sectors == 361, "1.870 Innenraumlagen in 361 Sektoren (docs/02 §5.2): " +
                                                       num(layers) + " in " + num(layer_sectors));
    check(bad_layers == 0 && bad_tail == 0, "Lagenköpfe: Boden zuerst, dann lückenlos, Art 6, Größe Breite x Höhe x 32, "
                                            "danach 256 Byte (belegt)");
    check(flat * 1000 / cells == 784, "78,4 % der Zellen flach (docs/02 §5.2)");
    check(corner_mismatch == 2420 && edge_mismatch == 2420,
          "geteilte Ecken benachbarter Zellen im Sektor: 2.420 von 97.574.400 verschieden, nie zwei an einer Kante "
          "(belegt; docs/02 §5.3 zählt anders 2.082 von 48.787.200)");
    check(bad_link == 0, "alle Kettenglieder im Archiv, jeder Datensatz trägt seinen eigenen Index");
    check(floor_double == 0 && floor_links == 6713135 && floor_orphans == 0,
          "Floor-Ketten erreichen jeden Datensatz außer 0 genau einmal (docs/02 §5.5): " + num(floor_links));
    check(static_double == 0 && static_links == 1038013 && static_orphans == 0 && from_layers == 2,
          "Static-Ketten erreichen jeden Datensatz außer 0 genau einmal, 2 davon nur über Lagenzellen (docs/02 §5.5 "
          "zählt 1.038.011 und 2 Waisen ohne die Lagen): " + num(static_links) + ", über Lagen " + num(from_layers));
    check(placed == 1038011 && placed_sprite == 586002 && placed_mini == 445943,
          "ohne die Lagen 1.038.011 platzierte Statics, 586.002 mit Sprite, 445.943 Miniaturen (docs/02 §6.1): " +
              num(placed) + ", " + num(placed_sprite) + ", " + num(placed_mini));
    check(parents == 1246 && children == 1870, "1.246 Eltern mit 1.870 Kindern (docs/02 §5.5): " + num(parents) +
                                                   " mit " + num(children));
    check(anchor_other_sector == 0 && building_cells == 107846 && building_cells - anchor_found == 27,
          "107.846 Gebäudezellen, Anker (+0x1C/+0x1D) immer im selben Sektor, bei 27 ohne Static mit Flag 0x10 "
          "(belegt): " + num(building_cells - anchor_found));
    // Naturen (oberes Halbbyte von +0x1F), Anteile in Promille gerundet wie docs/02 §5.2 sie nennt.
    auto permille = [&](int n) { return int(1000.0 * double(nature_counts[n]) / double(cells) + 0.5); };
    check(permille(1) == 43 && permille(3) == 131 && permille(4) == 165 && permille(9) == 77 && permille(13) == 244 &&
              permille(15) == 32,
          "Naturen DESERT 4,3 %, WALD 13,1 %, GRASS 16,5 %, WATERA 7,7 %, IND-STONE 24,4 %, KIES 3,2 % (docs/02 §5.2)");
}

// Alle Static- und Floor-Datensätze einzeln (OpenSacred docs/02 §5.5 und §6.1).
SACRED_TEST_DATA(world_records_all) {
    const auto t0 = std::chrono::steady_clock::now();
    StaticArchive statics(path_join(game_dir, "World/Static.PAK"));
    FloorArchive floors(path_join(game_dir, "World/Floor.PAK"));
    ItemTypes items(path_join(game_dir, "PAK/Items.pak"));
    SpriteTable sprites(path_join(game_dir, "PAK/mixed.pak"));
    uint64_t bad_index = 0, bad_type = 0, type0 = 0, bad_mask = 0, mask1 = 0, mask_hi = 0, minis = 0, with_sprite = 0;
    uint64_t sprite_named = 0, buildings = 0, open_buildings = 0, shadow_types = 0;
    for (uint32_t i = 1; i < statics.count(); ++i) {
        const StaticObject s = statics.get(i);
        if (s.index != i) ++bad_index;
        const StaticItemType& t = items.type(s.type);
        if (!t.used) ++bad_type;
        if (s.type == 0) ++type0;
        if (!(s.flags & kStaticMiniature) && t.sprite) ++sprite_named;
        const uint16_t m = s.mask;
        if (m != 0 && m != 1 && m != 2 && m != 4 && m != 8 && m != 16) ++bad_mask;
        if ((m & 0xFF) == 1) ++mask1;
        if (m >> 8) ++mask_hi;
        if (s.flags & kStaticMiniature) {
            ++minis;
        } else if (t.sprite && sprites.valid(t.sprite) && sprites.sprite(t.sprite).piece_count) {
            ++with_sprite;
        }
        if (s.flags & kStaticBuilding) {
            ++buildings;
            if (s.flags & 0x400) ++open_buildings;
        }
        if (t.flags & kTypeShadow) ++shadow_types;
    }
    check(statics.get(0).index == 0 && statics.get(0).type == 0, "Static 0 ist leer");
    check(bad_index == 0, "jeder Static-Datensatz trägt seinen eigenen Index");
    check(bad_type == 2361 && type0 == 1871,
          "2.361 Statics nennen einen leeren Platz in Items.pak, 1.871 davon Typ 0 (belegt, sie zeichnen nichts): " +
              num(bad_type) + ", " + num(type0));
    check(bad_mask == 0 && mask_hi == 0, "Maske +0x2B als u16 ist 0 oder ein Bit 1..16 (docs/02 §5.5)");
    check(mask1 == 542635, "542.635 Statics mit Maske 1 (docs/02 §5.5): " + num(mask1));
    check(minis == 445943, "445.943 Miniaturen (Flag 0x20, docs/02 §6.1): " + num(minis));
    check(sprite_named == 586004 && with_sprite == 585934,
          "586.004 Statics (ohne Miniaturen) nennen einen Sprite, 70 davon einen ohne Stücke (belegt; docs/02 §6.1 "
          "zählt 586.002 ohne die Lagenketten): " + num(sprite_named) + ", mit Stücken " + num(with_sprite));
    check(open_buildings == 253, "253 offene Gebäude (Flag 0x10 und 0x400, docs/re/drawing.md): " + num(open_buildings) +
                                     " von " + num(buildings));
    check(shadow_types == 356356, "356.356 Statics mit Schattentyp (docs/re/drawing.md): " + num(shadow_types));

    uint64_t bad_floor = 0, bad_fill = 0, bad_tiles = 0, art0 = 0, art0_nomask = 0, no_mask = 0;
    uint32_t max_art = 0, max_mask = 0;
    for (uint32_t i = 1; i < floors.count(); ++i) {
        const FloorPatch f = floors.get(i);
        if (f.index != i) ++bad_floor;
        if (f.fill != 0 && f.fill != kNoLink) ++bad_fill;
        if (f.art >= 90132 || f.mask >= 90132) ++bad_tiles;
        if (f.art == 0) ++art0;
        if (f.art == 0 && f.mask == 0) ++art0_nomask;
        if (f.mask == 0) ++no_mask;
        max_art = (std::max)(max_art, f.art);
        max_mask = (std::max)(max_mask, f.mask);
    }
    std::printf("     %.1f s, Auflagen ohne Maske %llu, größte Maskenkachel %u\n", seconds_since(t0),
                (unsigned long long)no_mask, max_mask);
    check(bad_floor == 0 && bad_fill == 0, "jeder Floor-Datensatz trägt seinen Index, +0x08 ist 0 oder 0xCDCDCDCD");
    check(bad_tiles == 0 && max_art == 90131,
          "Bildkachel (17 Bit) reicht genau bis zur letzten Kachel 90.131, Maske unter 90.132 "
          "(openheilig floor.pak, Teilung 17/15)");
    check(art0 == 3369 && art0_nomask == 0, "3.369 Auflagen haben Bildkachel 0, alle mit Maske (belegt): " + num(art0));
}

// tiles.pak, mixed.pak, Items.pak (OpenSacred docs/02 §3.3, §5.5, §6.1) und die Texturen, die sie nennen.
SACRED_TEST_DATA(world_tables_all) {
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    TileTable tiles(path_join(game_dir, "PAK/tiles.pak"));
    check(tiles.count() == 90132 && tiles.group_count() == 5008 && tiles.bad_diamonds == 0 && tiles.mixed_groups == 0 &&
              tiles.bad_constants == 0,
          "tiles.pak: 90.132 Kacheln, Raute = Index % 18, 5.008 Gruppen zu 18 mit einem Namen und einer Textur, "
          "+0x28 = 0, +0x2C = 65536");
    uint32_t bad_sheet = 0;
    std::set<uint32_t> sheets;
    for (uint32_t g = 0; g < tiles.group_count(); ++g) {
        const TileInfo& t = tiles.tile(g * 18);
        sheets.insert(t.texture);
        const std::string& n = tiles.group_name(g * 18);
        if (t.texture >= tex.count() || tex.info(t.texture).width != 256 || tex.info(t.texture).height != 256 ||
            n.compare(0, 3, "iso") != 0)
            ++bad_sheet;
    }
    check(bad_sheet == 0 && sheets.size() == 5008, "jede Gruppe heißt iso*.tga und nennt ein eigenes 256er-Blatt in "
                                                   "texture.pak");

    SpriteTable sprites(path_join(game_dir, "PAK/mixed.pak"));
    uint32_t with = 0, without = 0, past = 0, bad_anchor = 0, bad_piece = 0, bad_uv = 0;
    std::set<uint32_t> atlases;
    for (uint32_t i = 1; i < sprites.count(); ++i) {
        const Sprite& s = sprites.sprite(i);
        if (!s.piece_count) {
            ++without;
            continue;
        }
        ++with;
        int minx = 1 << 30, miny = 1 << 30;
        for (uint32_t k = 0; k < s.piece_count; ++k) {
            const SpritePiece& p = sprites.piece(s.first_piece + k);
            atlases.insert(p.texture);
            minx = (std::min)(minx, int(p.x0));
            miny = (std::min)(miny, int(p.y0));
            if (p.x1 > s.width || p.y1 > s.height) ++past;
            if (p.x1 <= p.x0 || p.y1 <= p.y0) ++bad_piece;
            // Stück ist im Atlas so groß wie im Sprite und liegt auf ganzen Texeln (docs/02 §3.3).
            const float aw = (p.u1 - p.u0) * 256.0f, ah = (p.v1 - p.v0) * 256.0f;
            if (aw != float(p.x1 - p.x0) || ah != float(p.y1 - p.y0) || p.u0 * 256.0f != float(int(p.u0 * 256.0f)) ||
                p.v0 * 256.0f != float(int(p.v0 * 256.0f)))
                ++bad_uv;
        }
        if (s.dx != -minx || s.dy != -miny) ++bad_anchor;
    }
    uint32_t bad_atlas = 0;
    for (uint32_t a : atlases)
        if (a >= tex.count() || tex.info(a).name.compare(0, 3, "MIX") != 0 || tex.info(a).width != 256 ||
            tex.info(a).height != 256)
            ++bad_atlas;
    check(sprites.count() == 32096 && with == 16255 && without == 15840,
          "mixed.pak: 32.096 Einträge, 16.255 Sprites mit Stücken, 15.840 ohne (docs/02 §3.3): " + num(with) + "/" +
              num(without));
    check(sprites.piece_count() == 209956 && past == 62406 && bad_piece == 0,
          "209.956 Stücke, 62.406 ragen über Breite oder Höhe (docs/02 §3.3): " + num(sprites.piece_count()) + ", " +
              num(past));
    check(bad_uv == 0, "jedes Stück ist im Atlas so groß wie im Sprite und liegt auf ganzen Texeln");
    check(bad_anchor == 372, "dx, dy ist die Verneinung der kleinsten Stückecke bei 15.883 Sprites, bei 372 nicht "
                             "(belegt; openheilig: nicht anwenden): " + num(bad_anchor));
    check(atlases.size() == 10585 && bad_atlas == 0,
          "die Stücke nennen 10.585 Atlanten MIX*.444 zu 256 x 256 (docs/02 §3.3): " + num(atlases.size()));

    ItemTypes items(path_join(game_dir, "PAK/Items.pak"));
    std::map<int, uint32_t> kinds;
    uint32_t bad_sprite = 0;
    for (uint32_t i = 0; i < items.count(); ++i) {
        const StaticItemType& t = items.type(i);
        if (!t.used) continue;
        ++kinds[t.kind];
        if (t.sprite >= sprites.count()) ++bad_sprite;
    }
    check(items.used_count() == 17408, "Items.pak: 17.408 belegte Plätze (docs/02 §6.1)");
    check(kinds[9] == 9010 && kinds[25] == 4533 && kinds[2] == 2485 && kinds[13] == 737 && kinds[34] == 543 &&
              kinds[12] == 38 && kinds[29] == 11 && kinds[8] == 8 && kinds[6] == 5 && kinds[1] == 2 && kinds[0] == 36,
          "Arten 9: 9.010, 25: 4.533, 2: 2.485, 13: 737, 34: 543, 12: 38, 29: 11, 8: 8, 6: 5, 1: 2, 0: 36 (docs/02 §6.1)");
    check(bad_sprite == 0, "jeder Typ nennt einen Sprite innerhalb von mixed.pak");

    // Texturen, die die Darstellung nach Namen sucht.
    check(tex.find("SHADOW_TREE00.TGA") == 14942, "SHADOW_TREE00.TGA ist texture.pak 14942 (docs/02 §6.1)");
    uint32_t missing = 0;
    for (int m = 0; m < 14; ++m) {
        const LiquidMaterial& mat = liquid_material(m);
        for (int f = 0; f < mat.frames; ++f) {
            char name[48];
            std::snprintf(name, sizeof(name), "%s%02d.TGA", mat.series, f);
            if (tex.find(name) < 0) ++missing;
        }
    }
    check(missing == 0, "alle Bilder der 14 Flüssigkeitsmaterialien liegen in texture.pak (docs/02 §5.2)");
}

// Startsektor 50,39: Lagen, Zeichenlisten und ein Bild (OpenSacred docs/02 §5.2, §6.1, docs/re/drawing.md).
SACRED_TEST_DATA(world_start_sector) {
    Vfs vfs(game_dir, "");
    WorldData world(vfs);
    const SectorKey* key = world.sectors.find(50, 39);
    check(key != nullptr, "Sektor 50,39 vorhanden");
    if (!key) return;
    LoadedSector ls = load_sector(world, *key);
    check(ls.sector.name == "Sector 50,39", "Name \"Sector 50,39\"");
    check(ls.sector.layers.size() == 2 && ls.sector.layers[1].x == 3213 && ls.sector.layers[1].y == 2502 &&
              ls.sector.layers[1].width == 34 && ls.sector.layers[1].height == 30,
          "Innenraum des Klosters: Lage 34 x 30 ab Zelle 3213,2502 (docs/02 §5.2)");
    int list_counts[5] = {}, minis0 = 0, shadow_types = 0, list1 = 0;
    for (const StaticObject& s : ls.statics) {
        const StaticItemType& t = world.items.type(s.type);
        if (t.flags & kTypeShadow) ++shadow_types;
        if (static_shadow_in_list1(s, t)) ++list1;
        const int l = static_draw_list(s, t);
        if (l < 0) continue;
        ++list_counts[l];
        if (l == 0 && (s.flags & kStaticMiniature)) ++minis0;
    }
    std::printf("     Listen 0..4 ohne Gebäudeprüfung: %d (davon %d Miniaturen), %d, %d, %d, %d; Liste 1: %d\n",
                list_counts[0], minis0, list_counts[1], list_counts[2], list_counts[3], list_counts[4], list1);
    check(list_counts[0] == 442 && minis0 == 186 && list_counts[2] == 5 && list_counts[4] == 3,
          "Liste 0: 442 Statics (186 Miniaturen), Liste 2: 5, Liste 4: 3 (docs/02 §6.1)");
    check(shadow_types == 267, "267 Statics mit Schatten (docs/re/drawing.md): " + num(shadow_types));

    const LoadedSector* l40 = nullptr;
    WorldRenderer renderer(world);
    l40 = renderer.sector(50, 40);
    check(l40 && l40->sector.layers.size() >= 2 && l40->sector.layers[1].x == 3249 && l40->sector.layers[1].y == 2568 &&
              l40->sector.layers[1].width == 12 && l40->sector.layers[1].height == 12,
          "Sektor 50,40: Haus mit Lage 12 x 12 ab 3249,2568 (docs/02 §5.2)");

    // Lücken im Boden: Hintergrund Magenta, nur Boden gezeichnet, an Hügeln und Sektorgrenzen vorbei.
    Image img(1280, 720);
    renderer.background = 0xFFFF00FFu;
    renderer.draw_statics = renderer.draw_floors = renderer.draw_liquids = false;
    uint32_t gaps = 0;
    const int probe_cells[][2] = {{3237, 2520}, {3200, 2496}, {3263, 2559}, {3230, 2546}};
    for (const auto& pc : probe_cells) {
        renderer.render(img, cell_world_x(pc[0], pc[1]), cell_world_y(pc[0], pc[1]), 0.0);
        for (uint32_t p : img.pixels) gaps += p == 0xFFFF00FFu ? 1 : 0;
    }
    check(gaps == 0, "Boden ohne Lücken an vier Stellen um den Start, auch über Sektorgrenzen: " + num(gaps) + " Pixel");
    renderer.background = 0xFF000000u;
    renderer.draw_statics = renderer.draw_floors = renderer.draw_liquids = true;

    const auto t0 = std::chrono::steady_clock::now();
    renderer.render(img, cell_world_x(3237, 2520), cell_world_y(3237, 2520), 0.0);
    const double first = seconds_since(t0);
    const auto t1 = std::chrono::steady_clock::now();
    renderer.render(img, cell_world_x(3237, 2520) + 7, cell_world_y(3237, 2520), 0.0);
    const double second = seconds_since(t1);
    const RenderStats& st = renderer.stats();
    std::printf("     Bild 1280 x 720: erstes %.2f s, zweites %.3f s; %d Bodenzellen, %d Auflagen, %d Sprites, "
                "%d Miniaturen, %d Schatten, %d ohne Sprite, %d Sektoren geladen\n",
                first, second, st.ground_cells, st.floor_patches, st.sprites, st.miniatures, st.shadows,
                st.missing_sprites, st.sectors_loaded);
    check(st.sprites > 50 && st.miniatures > 50 && st.shadows > 50 && st.floor_patches > 100 && st.missing_sprites == 0,
          "Bild vor der Kapelle: Sprites, Miniaturen, Schatten, Auflagen, kein Static ohne Sprite");
}
