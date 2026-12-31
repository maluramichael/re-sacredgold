// Broken game files must end in an exception, never in a crash, a read out of bounds or a giant allocation. The cases
// change bytes at random places, always the same ones (seeded), or build small files whose sizes lie. They find most
// with the sanitizers (docs/cpp-rules.md of anvil) and ASAN_OPTIONS=max_allocation_size_mb=1024, which turns a size
// that was believed unchecked into an error. SACRED_TEST_BROKEN_ROUNDS sets how often each file is changed.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "assets/pak.h"
#include "assets/texture.h"
#include "audio/mp3.h"
#include "audio/wave.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/sector_store.h"
#include "gamedata/bin_tables.h"
#include "gamedata/creatures.h"
#include "gamedata/hero_template.h"
#include "gamedata/items.h"
#include "gamedata/motions.h"
#include "gamedata/original_save.h"
#include "gamedata/sound_pak.h"
#include "gamedata/sound_profiles.h"
#include "gamedata/text.h"
#include "gamedata/triggers.h"
#include "gamedata/weapons.h"
#include "model/anim.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "model/render.h"
#include "mods/mod_set.h"
#include "net/protocol.h"
#include "original_save_fixture.h"
#include "re/inflate.h"
#include "script/assembler.h"
#include "script/defpos.h"
#include "script/disasm.h"
#include "script/netscript.h"
#include "script/vectoren.h"
#include "ui/bmp.h"
#include "world/objects.h"
#include "world/sectors.h"
#include "world/tables.h"

using namespace sacred;
using sacred::test::check;
using namespace sacred::test::fixture;

namespace {

// A file in the temp folder for the readers that open a path. It is gone at the end of the case.
class TempFile {
public:
    TempFile(const char* name, const Bytes& bytes) : path_(path_join(temp_directory(), name)) {
        write_file(path_, bytes);
    }
    ~TempFile() { re::remove_file(path_); }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
    TempFile(TempFile&&) = delete;
    TempFile& operator=(TempFile&&) = delete;
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

struct Reader {
    const char* name;
    const char* magic;  // the first bytes that noise gets, so that it passes the first check
    std::function<void(const Bytes&)> read;
};

void read_model(const Bytes& b) {
    const GrnFile file = parse_grn(view(b));
    ModelInstance model(file, 1.0f);
    model.set_animation(std::make_shared<GrnFile>(file));
    for (const float part : {0.0f, 0.4f, 1.0f}) model.update(model.duration() * part);
}

void read_code(const Bytes& b) {
    script::scan_code(view(b));
    script::disassemble_stream(view(b));
}

void read_text(const Bytes& b) {
    const TextTable table(b);
    for (const TextEntry& e : table.entries()) table.utf8(e);
}

void read_mod_texts(const Bytes& b) {
    const std::string text(b.begin(), b.end());
    parse_mod_ini(text);
    parse_csv(text);
    std::vector<std::string> errors;
    parse_mod_texts(text, &errors);
    script::assemble(text);
}

void read_packet(const Bytes& b) {
    const auto each = [&](const auto& decode) {
        net::PacketReader r(b);
        decode(r);
    };
    uint32_t number = 0, ip = 0;
    uint16_t port = 0;
    each([](net::PacketReader& r) {
        net::HelloMsg m;
        net::decode_hello(r, &m);
    });
    each([](net::PacketReader& r) {
        net::WelcomeMsg m;
        net::decode_welcome(r, &m);
    });
    each([](net::PacketReader& r) {
        net::RefuseMsg m;
        net::decode_refuse(r, &m);
    });
    each([](net::PacketReader& r) {
        net::PlayerInfoMsg m;
        net::decode_player_info(r, &m);
    });
    each([](net::PacketReader& r) {
        net::HeroLookMsg m;
        net::decode_hero_look(r, &m);
    });
    each([](net::PacketReader& r) {
        net::ChatMsg m;
        net::decode_chat(r, &m);
    });
    each([](net::PacketReader& r) {
        net::RegisterMsg m;
        net::decode_register(r, &m);
    });
    each([](net::PacketReader& r) {
        net::RegisteredMsg m;
        net::decode_registered(r, &m);
    });
    each([](net::PacketReader& r) {
        net::ListingMsg m;
        net::decode_listing(r, &m);
    });
    each([&](net::PacketReader& r) {
        net::HeroNetState s;
        net::decode_own_state(r, &number, &s);
    });
    each([&](net::PacketReader& r) {
        std::vector<net::PlayerStateEntry> l;
        net::decode_player_states(r, &number, &l);
    });
    each([&](net::PacketReader& r) { net::decode_address_msg(r, &number, &ip, &port); });
}

template <typename Table>
void parse_table(const Bytes& b) {
    Table::parse(view(b));
}

const std::vector<Reader>& readers() {
    static const std::vector<Reader> list = {
        {"deflate", "\x78\x9c", [](const Bytes& b) { re::zlib_decompress(view(b)); }},
        {"tga", "", [](const Bytes& b) { decode_tga(view(b)); }},
        {"png", "\x89PNG\r\n\x1a\n", [](const Bytes& b) { decode_png(view(b)); }},
        {"bmp", "BM", [](const Bytes& b) { decode_bmp(view(b)); }},
        {"wave", "RIFF", [](const Bytes& b) { decode_wave(WaveFile::parse(view(b))); }},
        {"mp3", "\xff\xfb\x90", [](const Bytes& b) { decode_mp3(view(b)); }},
        {"model", "", read_model},
        {"texts", "", read_text},
        {"triggers", "TRG\x01", parse_table<TriggerTable>},
        {"creatures", "CIF", parse_table<CreatureTable>},
        {"weapons", "WPN\x08", parse_table<WeaponTable>},
        {"motions", "MHP\x01", parse_table<MotionTable>},
        {"balance", "", parse_table<BalanceTable>},
        {"world", "", parse_table<WorldBin>},
        {"world 2", "", parse_table<World2Bin>},
        {"sets", "", parse_table<SetsBin>},
        {"wpmod", "", parse_table<WpmodBin>},
        {"wea", "", parse_table<WeaBin>},
        {"stairs", "", parse_table<TreppeBin>},
        {"static remap", "map", parse_table<StaticRemapBin>},
        {"points", "", parse_table<PointsBin>},
        {"rust", "", parse_table<RustBin>},
        {"hero", "AMH", parse_table<HeroTemplate>},
        {"original save", "AMS\x1b", [](const Bytes& b) { read_original_save(view(b)); }},
        {"quest state", "", [](const Bytes& b) { read_original_quest_state(view(b)); }},
        {"scripts", "", read_code},
        {"script index", "", [](const Bytes& b) { script::parse_vectoren(view(b)); }},
        {"script places", "", [](const Bytes& b) { script::parse_defpos(view(b)); }},
        {"mod texts", "", read_mod_texts},
        {"packets", "", read_packet},
    };
    return list;
}

// An exception with a message is the right answer to a broken file. Running out of memory is not: then a size from
// the file was believed.
void expect_no_giant_allocation(const std::string& what, const std::function<void()>& read) {
    try {
        read();
    } catch (const std::bad_alloc&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::length_error&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::exception& e) {
        if (!*e.what()) check(false, what + ": exception without a message");
    }
}

// The reader refuses the file by itself.
bool refuses(const std::function<void()>& read) {
    try {
        read();
    } catch (const std::runtime_error&) {
        return true;
    } catch (const std::out_of_range&) {
        return true;
    } catch (const std::exception&) {
        return false;
    }
    return false;
}

uint32_t next_random(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

size_t below(uint32_t& state, size_t limit) {
    return limit == 0 ? 0 : (next_random(state) >> 2) % limit;
}

// Overwrites a value of 1, 2 or 4 bytes with one that is likely to hurt: limits, small numbers, neighbours of the old.
void change_value(Bytes& bytes, size_t at, uint32_t& state) {
    static constexpr uint32_t kNasty[] = {0,       1,          2,          0x7f,       0xff,       0x7fff,    0xffff,
                                          0x10000, 0x7fffffff, 0x80000000, 0xffffffff, 0x7fc00000, 0x7f800000};
    static constexpr size_t kWidths[] = {1, 2, 4};
    const size_t width = (std::min)(kWidths[below(state, std::size(kWidths))], bytes.size() - at);
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, width);
    switch (below(state, 3)) {
        case 0:
            value = kNasty[below(state, std::size(kNasty))];
            break;
        case 1:
            value = next_random(state);
            break;
        default:
            value += uint32_t(below(state, 9)) - 4u;
            break;
    }
    std::memcpy(bytes.data() + at, &value, width);
}

int rounds(int normal) {
    const char* text = std::getenv("SACRED_TEST_BROKEN_ROUNDS");
    return text ? std::atoi(text) : normal;
}

// Changes one to four values, half of them in the first bytes, where the counts and offsets are, and cuts off every
// eighth file.
void read_changed(const std::string& what, const Bytes& original, int count,
                  const std::function<void(const Bytes&)>& read) {
    check(!original.empty(), what + ": there is something to change");
    if (original.empty()) return;
    expect_no_giant_allocation(what, [&] { read(original); });
    uint32_t state = 0x7654321u;
    for (int round = 0; round < count; ++round) {
        Bytes bytes = original;
        for (size_t n = below(state, 4) + 1; n > 0; --n) {
            const size_t reach = below(state, 2) == 0 ? (std::min)(bytes.size(), size_t(0x200)) : bytes.size();
            change_value(bytes, below(state, reach), state);
        }
        if (below(state, 8) == 0) bytes.resize(below(state, bytes.size()));
        expect_no_giant_allocation(what + " round " + std::to_string(round), [&] { read(bytes); });
    }
    check(true, what + ": " + std::to_string(count) + " changed files read");
}

void read_changed_file(const std::string& path, int count, const std::function<void(const Bytes&)>& read) {
    read_changed(path, read_file(path), count, read);
}

void read_textures(const std::string& path) {
    const TextureArchive archive(path);
    for (uint32_t i = 0; i < archive.count(); ++i)
        expect_no_giant_allocation("texture " + std::to_string(i), [&] { archive.decode(i); });
}

// A PAK with a header of 0x100 bytes, one directory entry and the data behind it.
Bytes pak_with_one_entry(const char (&magic)[4], uint8_t version, const Bytes& data) {
    Bytes b(0x10c);
    std::memcpy(b.data(), magic, 3);
    b[3] = version;
    set32(b, 4, 1);
    set32(b, 0x104, uint32_t(b.size()));
    append(b, data);
    return b;
}

struct GrnNode {
    uint32_t tag, descendants;
    Bytes data;
};

// The smallest Granny file with these nodes in its object section.
Bytes grn_file(std::vector<GrnNode> nodes) {
    nodes.push_back({kGrnEnd, 0, {}});
    Bytes section(16 + nodes.size() * 12);
    set32(section, 0, uint32_t(nodes.size()));
    for (size_t i = 0; i < nodes.size(); ++i) {
        set32(section, 16 + i * 12, nodes[i].tag);
        set32(section, 20 + i * 12, uint32_t(section.size()));
        set32(section, 24 + i * 12, nodes[i].descendants);
        append(section, nodes[i].data);
    }
    Bytes b(0x60 + 20);
    set32(b, 0x40, 0xCA5E0000);
    set32(b, 0x44, 1);
    set32(b, 0x60, 0xCA5E0103);
    set32(b, 0x68, uint32_t(b.size()));
    append(b, section);
    set32(b, 0x50, uint32_t(b.size() - 0x40));
    return b;
}

// One bone that turns at the given times.
Bytes grn_with_track(const std::vector<float>& times) {
    Bytes strings, name_key, name_value, reference, bone(68), channels, track;
    add32(strings, 2);
    add32(strings, 17);
    for (const char c : std::string("__ObjectName\0Bip\0", 17)) strings.push_back(uint8_t(c));
    add32(name_key, 0);
    add32(name_value, 0);
    add32(name_value, 1);
    add32(reference, 1);
    add32(channels, 1);
    for (const uint32_t v : {1u, 0u, 1u, 1u, 1u, 1u, 0u, uint32_t(times.size()), 0u, 0u, 1u, 2u, 0u}) add32(track, v);
    for (const float t : times) {
        track.resize(track.size() + 4);
        setf(track, track.size() - 4, t);
    }
    track.resize(track.size() + times.size() * 16);
    return grn_file({{kGrnStrings, 0, strings},
                     {kGrnObjectSection, 5, {}},
                     {kGrnObject, 4, {}},
                     {kGrnProperties, 3, {}},
                     {kGrnProperty, 2, name_key},
                     {kGrnValues, 1, {}},
                     {kGrnValue, 0, name_value},
                     {kGrnChannelSection, 2, {}},
                     {kGrnChannel, 1, {}},
                     {kGrnReference, 0, reference},
                     {kGrnSkeletonSection, 3, {}},
                     {kGrnSkeleton, 2, {}},
                     {kGrnBoneList, 1, {}},
                     {kGrnBone, 0, bone},
                     {kGrnFormSection, 4, {}},
                     {kGrnForm, 3, {}},
                     {kGrnFormSkeletons, 2, {}},
                     {kGrnFormSkeleton, 1, {}},
                     {kGrnFormBoneChannels, 0, channels},
                     {kGrnAnimationSection, 3, {}},
                     {kGrnAnimation, 2, {}},
                     {kGrnTrackList, 1, {}},
                     {kGrnTrack, 0, track}});
}

// One raw texture of this size, with the data of one pixel.
Bytes grn_with_texture(uint32_t width, uint32_t height) {
    Bytes picture;
    for (const uint32_t v : {width, height, uint32_t(kGrnTexRgba), 0xffffffffu}) add32(picture, v);
    return grn_file({{kGrnTextureSection, 3, {}},
                     {kGrnTexture, 2, {}},
                     {kGrnTextureImages, 1, {}},
                     {kGrnTextureImage, 0, picture}});
}

constexpr size_t kLayersAt = 0x20 + size_t(kSectorCells) * kSectorCells * kCellBytes;

// sectors.keyx with one sector, whose block has the given number of layers in the directory.
Bytes sector_key(const Bytes& packed_block, size_t unpacked_size, uint32_t layers) {
    Bytes b(0x100 + 768);
    std::memcpy(b.data(), "WLK\x05", 4);
    set32(b, 4, 1);
    set32(b, 0x100 + 0x6c, layers);
    set32(b, 0x100 + 0xf0, uint32_t(packed_block.size()));
    set32(b, 0x100 + 0x108, uint32_t(unpacked_size));
    return b;
}

// zlib stream of stored blocks.
Bytes zlib_stream(const Bytes& raw) {
    const Bytes section = packed(raw);
    return Bytes(section.begin() + 32, section.end());
}

// The bytes as they are, and with the right first bytes.
void read_with_and_without_magic(const Reader& r, Bytes bytes) {
    expect_no_giant_allocation(r.name, [&] { r.read(bytes); });
    const size_t length = (std::min)(std::strlen(r.magic), bytes.size());
    std::copy_n(r.magic, length, bytes.begin());
    expect_no_giant_allocation(r.name, [&] { r.read(bytes); });
}

}  // namespace

SACRED_TEST(broken_noise_in_every_reader) {
    uint32_t state = 0x2468ace1u;
    for (const Reader& r : readers()) {
        for (const size_t size : {0u, 1u, 4u, 16u, 0x7cu, 0x100u, 0x10cu, 0x1000u}) {
            Bytes noise(size);
            std::generate(noise.begin(), noise.end(), [&] { return uint8_t(below(state, 256)); });
            read_with_and_without_magic(r, Bytes(size, 0));
            read_with_and_without_magic(r, Bytes(size, 0xff));
            read_with_and_without_magic(r, noise);
        }
    }
    check(true, std::to_string(readers().size()) + " readers survive zeros, ones and noise");
}

SACRED_TEST(broken_changed_made_up_files) {
    Image picture(16, 9);
    for (size_t i = 0; i < picture.pixels.size(); ++i) picture.pixels[i] = 0xff000000u | uint32_t(i / 3 * 77777);
    for (const bool runs : {false, true})
        read_changed(runs ? "tga with runs" : "tga", encode_tga(picture, runs), rounds(400),
                     [](const Bytes& b) { decode_tga(view(b)); });
    read_changed("model", grn_with_track({0.0f, 1.0f, 2.0f}), rounds(2000), read_model);
    read_changed("original save", synthetic_save(), rounds(200), [](const Bytes& b) { read_original_save(view(b)); });
    read_changed("quest state", quest_part(), rounds(200), [](const Bytes& b) { read_original_quest_state(view(b)); });
}

SACRED_TEST(broken_deflate_size) {
    const Bytes stream = zlib_stream(Bytes(100, 7));
    const Bytes out = re::zlib_decompress(view(stream), 0xfffffff0u);
    check(out.size() == 100 && out.capacity() < 0x100000, "a size the stream cannot reach is not allocated");
}

SACRED_TEST(broken_picture_sizes) {
    Bytes tga(18 + 64);
    tga[2] = 10;  // true colour in runs
    set16(tga, 12, 0xffff);
    set16(tga, 14, 0xffff);
    tga[16] = 32;
    check(refuses([&] { decode_tga(view(tga)); }), "TGA: more pixels than the runs can give are refused");
    tga[2] = 2;  // true colour, 32768 x 32768 x 4 is 0 in 32 bits
    set16(tga, 12, 0x8000);
    set16(tga, 14, 0x8000);
    check(refuses([&] { decode_tga(view(tga)); }), "TGA: a size that overflows 32 bits is refused");
    Bytes bmp(54);
    bmp[0] = 'B';
    bmp[1] = 'M';
    set32(bmp, 10, 54);
    set32(bmp, 14, 40);
    set32(bmp, 18, 1);
    set32(bmp, 22, 0x80000000u);
    set16(bmp, 28, 24);
    check(refuses([&] { decode_bmp(view(bmp)); }), "BMP: a height without a positive counterpart is refused");
}

SACRED_TEST(broken_random_access) {
    const TempFile file("sacred_broken_random.bin", Bytes(64));
    const RandomAccessFile random(file.path());
    check(refuses([&] { random.read_at(8, size_t(0xfffffff0u)); }), "more bytes than the file has are refused");
}

SACRED_TEST(broken_texture_size) {
    for (const uint8_t format : {uint8_t(kTexArgb4444Zlib), uint8_t(kTexArgb8888)}) {
        Bytes entry(0x50);
        set16(entry, 0x20, 0x8000);
        set16(entry, 0x22, 0x8000);
        entry[0x24] = format;
        append(entry, zlib_stream(Bytes(100, 7)));
        const TempFile file("sacred_broken_texture.pak", pak_with_one_entry("TEX", 3, entry));
        const TextureArchive archive(file.path());
        check(refuses([&] { archive.decode(0); }), "a texture with too little data is refused");
    }
}

SACRED_TEST(broken_model_archive_counts) {
    Bytes entry(ModelPak::kModelDescSize);
    std::memcpy(entry.data(), "WOLF.GRN", 8);
    Bytes pak = pak_with_one_entry("MDL", 1, entry);
    set32(pak, 0x08, 0xffffffffu);
    set32(pak, 0x0c, 2);  // the sum is 1 in 32 bits
    set32(pak, 0x10, ModelPak::kModelDescSize);
    set32(pak, 0x14, ModelPak::kMotionDescSize);
    const TempFile file("sacred_broken_models.pak", pak);
    check(refuses([&] { ModelPak(file.path()).find("BEAR"); }), "a sum of counts that overflows is refused");
}

SACRED_TEST(broken_model_numbers) {
    check(!refuses([] { read_model(grn_with_track({0.0f, 1.0f, 2.0f})); }), "the made-up model is sound");
    check(refuses([] { read_model(grn_with_track({0.0f, NAN, 2.0f})); }), "a key without a time is refused");
    check(refuses([] { read_model(grn_with_track({0.0f, 1.0f, NAN})); }), "a last key without a time is refused");
    check(refuses([] { read_model(grn_with_track({3.0f, 1.0f, 2.0f})); }), "times that go back are refused");
    Bytes strings;
    add32(strings, 0xffffffffu);
    add32(strings, 0);
    check(refuses([&] { parse_grn(view(grn_file({{kGrnStrings, 0, strings}}))); }),
          "more strings than bytes are refused");
    check(!refuses([] { parse_grn(view(grn_with_texture(1, 1))); }), "a made-up texture of one pixel is sound");
    check(refuses([] { parse_grn(view(grn_with_texture(0x80000000u, 0x80000000u))); }),
          "a texture whose size overflows 64 bits is refused");
}

SACRED_TEST(broken_script_regions) {
    Bytes index;
    for (const uint32_t count : {0u, 0u, 0xffffffffu}) add32(index, count);
    check(refuses([&] { script::parse_vectoren(view(index)); }), "more regions than bytes are refused");
}

SACRED_TEST(broken_sector_sizes) {
    Bytes block(kLayersAt + 2 * 36);
    const size_t second = kLayersAt + 36;
    set16(block, second + 8, 0x8000);  // 0x8000 x 0x1000 cells x 32 bytes is 0 in 32 bits
    set16(block, second + 10, 0x1000);
    const Bytes stream = zlib_stream(block);
    const TempFile data("sacred_broken_sectors.wldx", stream);
    const TempFile empty("sacred_broken_empty.pak", [] {
        Bytes b(0x100);
        std::memcpy(b.data(), "OBJ", 3);
        return b;
    }());
    {
        const TempFile keys("sacred_broken_sectors.keyx", sector_key(stream, block.size(), 0x071c71c8u));
        const SectorArchive sectors(keys.path(), data.path());
        check(refuses([&] { sectors.load(sectors.key(0)); }), "a sector with more layers than bytes is refused");
    }
    const TempFile keys("sacred_broken_sectors.keyx", sector_key(stream, block.size(), 2));
    const SectorArchive sectors(keys.path(), data.path());
    const auto loaded =
        game::load_sector_data(sectors, StaticArchive(empty.path()), FloorArchive(empty.path()), sectors.key(0));
    check(loaded->layers.size() == 2 && loaded->layers[1].cells.empty(), "a layer beyond its block stays empty");
}

SACRED_TEST_DATA(broken_tables) {
    const std::vector<std::pair<const char*, const char*>> files = {
        {"PAK/Creature.pak", "creatures"},
        {"PAK/MOTIONS.PAK", "motions"},
        {"World/Triggers.PAK", "triggers"},
        {"bin/Balance.bin", "balance"},
        {"bin/World.bin", "world"},
        {"bin/World2.bin", "world 2"},
        {"bin/sets.bin", "sets"},
        {"bin/wpmod.bin", "wpmod"},
        {"bin/wea.bin", "wea"},
        {"bin/treppe.bin", "stairs"},
        {"bin/static10_18.bin", "static remap"},
        {"bin/merc.bin", "points"},
        {"bin/Rust.bin", "rust"},
    };
    for (const auto& [path, name] : files) {
        const std::string wanted = name;
        const auto reader =
            std::find_if(readers().begin(), readers().end(), [&](const Reader& r) { return r.name == wanted; });
        read_changed_file(path_join(game_dir, path), rounds(60), reader->read);
    }
    read_changed_file(path_join(game_dir, "PAK/Weapon.pak"), rounds(10), parse_table<WeaponTable>);
    read_changed_file(path_join(game_dir, "scripts/us/global.res"), rounds(6), read_text);
}

SACRED_TEST_DATA(broken_heroes) {
    for (const char* name : {"Templates/Hero00.ptx", "Templates/Hero06.ptx"})
        read_changed_file(path_join(game_dir, name), rounds(300), parse_table<HeroTemplate>);
}

SACRED_TEST_DATA(broken_archives) {
    const auto from_file = [](const std::function<void(const std::string&)>& read) {
        return [read](const Bytes& b) {
            const TempFile copy("sacred_broken_archive.pak", b);
            read(copy.path());
        };
    };
    read_changed_file(path_join(game_dir, "PAK/texture03.pak"), rounds(200), from_file(read_textures));
    read_changed_file(path_join(game_dir, "PAK/models03.pak"), rounds(200), from_file([](const std::string& path) {
                          const ModelPak pak(path);
                          pak.find("NONE");
                          for (uint32_t i = 0; i < pak.count(); ++i)
                              expect_no_giant_allocation("model " + std::to_string(i),
                                                         [&] { read_model(pak.read_grn(i)); });
                      }));
    read_changed_file(path_join(game_dir, "PAK/Items03.pak"), rounds(10), from_file([](const std::string& path) {
                          ItemTable::load(path);
                          const ItemTypes types(path);
                      }));
    read_changed_file(path_join(game_dir, "PAK/sndProfiles.pak"), rounds(10),
                      from_file([](const std::string& path) { SoundProfileTable::load(path); }));
}

SACRED_TEST_DATA(broken_world_tables) {
    const auto open = [](const auto& read) {
        return [read](const Bytes& b) {
            const TempFile copy("sacred_broken_world.pak", b);
            read(copy.path());
        };
    };
    read_changed_file(path_join(game_dir, "PAK/tiles.pak"), rounds(6),
                      open([](const std::string& path) { const TileTable table(path); }));
    read_changed_file(path_join(game_dir, "PAK/mixed.pak"), rounds(6),
                      open([](const std::string& path) { const SpriteTable table(path); }));
    const std::string blocks = path_join(game_dir, "World/sectors.wldx");
    read_changed_file(path_join(game_dir, "World/sectors.keyx"), rounds(6), open([&](const std::string& path) {
                          const SectorArchive sectors(path, blocks);
                          for (uint32_t i = 0; i < (std::min)(sectors.count(), 4u); ++i)
                              expect_no_giant_allocation("sector " + std::to_string(i),
                                                         [&] { sectors.load(sectors.key(i)); });
                      }));
}

SACRED_TEST_DATA(broken_sector_blocks) {
    const SectorArchive real(path_join(game_dir, "World/sectors.keyx"), path_join(game_dir, "World/sectors.wldx"));
    const StaticArchive statics(path_join(game_dir, "World/Static.PAK"));
    const FloorArchive floors(path_join(game_dir, "World/Floor.PAK"));
    const SectorKey* key = real.find(50, 39);
    check(key != nullptr, "sector 50,39 is there");
    if (!key) return;
    read_changed("sector 50,39", real.inflate(*key), rounds(20), [&](const Bytes& block) {
        const Bytes stream = zlib_stream(block);
        const TempFile data("sacred_broken_block.wldx", stream);
        const TempFile keys("sacred_broken_block.keyx", sector_key(stream, block.size(), key->layer_count));
        const SectorArchive sectors(keys.path(), data.path());
        game::load_sector_data(sectors, statics, floors, sectors.key(0));
    });
}

SACRED_TEST_DATA(broken_models) {
    const ModelPak pak(path_join(game_dir, "PAK/models.pak"));
    std::vector<uint32_t> with_data;  // some entries have a name and no data
    for (uint32_t i = 0; i < pak.count(); ++i)
        if (pak.entry(i).data_size > 0) with_data.push_back(i);
    check(!with_data.empty(), "the archive has models");
    if (with_data.empty()) return;
    for (const size_t part : {0, 1, 2, 3}) {
        const uint32_t i = with_data[(with_data.size() - 1) * part / 3];
        read_changed("model " + pak.entry(i).name, pak.read_grn(i), rounds(40), read_model);
    }
}

SACRED_TEST_DATA(broken_sounds) {
    const SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    for (const SoundKind kind : {SoundKind::Wave, SoundKind::Mp3}) {
        const auto id = std::find_if(pak.ids().begin(), pak.ids().end(),
                                     [&](uint32_t candidate) { return pak.kind(candidate) == kind; });
        check(id != pak.ids().end(), "a sound of this kind is there");
        if (id == pak.ids().end()) continue;
        read_changed("sound " + std::to_string(*id), pak.read(*id), rounds(60), [&](const Bytes& b) {
            if (kind == SoundKind::Wave)
                decode_wave(WaveFile::parse(view(b)));
            else
                decode_mp3(view(b));
        });
    }
}

SACRED_TEST_DATA(broken_scripts) {
    const std::string dir = path_join(game_dir, "bin/NetScript");
    read_changed_file(path_join(dir, "Vectoren.bin"), rounds(10),
                      [](const Bytes& b) { script::parse_vectoren(view(b)); });
    read_changed_file(path_join(dir, "DefPos.bin"), rounds(10), [](const Bytes& b) { script::parse_defpos(view(b)); });
    read_changed_file(path_join(dir, "StartCode.bin"), rounds(6), read_code);
}

SACRED_TEST_DATA(broken_loading_picture) {
    read_changed_file(path_join(game_dir, "PAK/loading0.bmp"), rounds(20), [](const Bytes& b) { decode_bmp(view(b)); });
}
