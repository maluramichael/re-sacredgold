#include "flow/save_store.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>

#include "core/file.h"
#include "core/log.h"

namespace sacred {
namespace {

constexpr uint32_t kMagic = 0x46475352u;  // "RSGF"
constexpr int kPicW = 128, kPicH = 96;

void put32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i)));
}
void put64(std::vector<uint8_t>& v, uint64_t x) {
    for (int i = 0; i < 8; ++i) v.push_back(uint8_t(x >> (8 * i)));
}
void put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(uint8_t(x));
    v.push_back(uint8_t(x >> 8));
}

struct Reader {
    const std::vector<uint8_t>& d;
    size_t pos = 0;
    bool ok = true;
    bool need(size_t n) {
        if (!ok || n > d.size() - pos) ok = false;  // pos <= size; pos + n liefe in 32 Bit um
        return ok;
    }
    uint32_t u32() {
        if (!need(4)) return 0;
        uint32_t x = 0;
        for (int i = 0; i < 4; ++i) x |= uint32_t(d[pos + size_t(i)]) << (8 * i);
        pos += 4;
        return x;
    }
    uint64_t u64() {
        if (!need(8)) return 0;
        uint64_t x = 0;
        for (int i = 0; i < 8; ++i) x |= uint64_t(d[pos + size_t(i)]) << (8 * i);
        pos += 8;
        return x;
    }
    uint16_t u16() {
        if (!need(2)) return 0;
        const uint16_t x = uint16_t(d[pos] | (d[pos + 1] << 8));
        pos += 2;
        return x;
    }
};

// Liest Kopf (und mit with_state den Zustand); false bei jedem Fehler.
bool parse(const std::vector<uint8_t>& d, SaveFileData* out, bool with_state) {
    Reader r{d};
    if (r.u32() != kMagic || r.u32() != 1u) return false;
    out->time = int64_t(r.u64());
    const uint16_t nl = r.u16();
    if (!r.need(nl)) return false;
    out->name.assign(reinterpret_cast<const char*>(&d[r.pos]), nl);
    r.pos += nl;
    const uint32_t pl = r.u32();
    if (pl != 0 && pl != uint32_t(kPicW * kPicH * 4)) return false;
    if (!r.need(pl)) return false;
    out->picture = Image();
    if (pl) {
        out->picture = Image(kPicW, kPicH);
        std::memcpy(out->picture.pixels.data(), &d[r.pos], pl);
    }
    r.pos += pl;
    const uint32_t sl = r.u32();
    if (!r.need(sl)) return false;
    out->state.clear();
    if (with_state) out->state.assign(d.begin() + std::ptrdiff_t(r.pos), d.begin() + std::ptrdiff_t(r.pos + sl));
    return true;
}

}  // namespace

std::string original_save_name(int number) {
    char b[32];
    std::snprintf(b, sizeof(b), "GAME%02d.PAK", number);
    return b;
}

std::vector<int> original_save_numbers(const std::string& dir) {
    std::vector<int> out;
    if (!directory_exists(dir)) return out;
    for (int n = 0; n < kOriginalSaveCount; ++n)
        if (file_exists(path_join(dir, original_save_name(n)))) out.push_back(n);
    return out;
}

std::string SaveStore::file_name(int slot) {
    char b[32];
    std::snprintf(b, sizeof(b), "GAME%02d.RSG", slot);
    return b;
}

std::vector<SaveFileData> SaveStore::list() const {
    std::vector<SaveFileData> out;
    for (int slot = 0; slot < 100; ++slot) {
        const std::string p = path_join(dir_, file_name(slot));
        if (!file_exists(p)) continue;
        try {
            SaveFileData s;
            s.slot = slot;
            if (parse(read_file(p), &s, false)) out.push_back(std::move(s));
        } catch (const std::exception& e) {
            log_line("Spielstand: %s nicht lesbar: %s", p.c_str(), e.what());
        }
    }
    return out;
}

int SaveStore::free_slot() const {
    for (int slot = 1; slot < kAutoSaveFirstSlot; ++slot)
        if (!file_exists(path_join(dir_, file_name(slot)))) return slot;
    return -1;
}

bool SaveStore::write(const SaveFileData& s) const {
    try {
        CreateDirectoryA(dir_.c_str(), nullptr);
        std::vector<uint8_t> d;
        put32(d, kMagic);
        put32(d, 1);
        put64(d, uint64_t(s.time));
        const std::string name = s.name.substr(0, 255);
        put16(d, uint16_t(name.size()));
        d.insert(d.end(), name.begin(), name.end());
        if (s.picture.width == kPicW && s.picture.height == kPicH) {
            put32(d, uint32_t(kPicW * kPicH * 4));
            const uint8_t* p = reinterpret_cast<const uint8_t*>(s.picture.pixels.data());
            d.insert(d.end(), p, p + kPicW * kPicH * 4);
        } else {
            put32(d, 0);
        }
        put32(d, uint32_t(s.state.size()));
        d.insert(d.end(), s.state.begin(), s.state.end());
        // Erst in eine Hilfsdatei, dann umbenennen: ein Abbruch lässt keinen halben Spielstand zurück.
        const std::string path = path_join(dir_, file_name(s.slot));
        const std::string tmp = path + ".tmp";
        write_file(tmp, d);
        // WRITE_THROUGH: erst zurück, wenn die Umbenennung auf der Platte steht.
        if (MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileA(tmp.c_str());
        return false;
    } catch (const std::exception&) {
        return false;
    }
}

bool SaveStore::read(int slot, SaveFileData* out) const {
    try {
        out->slot = slot;
        return parse(read_file(path_join(dir_, file_name(slot))), out, true);
    } catch (const std::exception&) {
        return false;
    }
}

bool SaveStore::remove(int slot) const {
    return DeleteFileA(path_join(dir_, file_name(slot)).c_str()) != 0;
}

Image SaveStore::thumbnail(const Image& full) {
    if (full.empty()) return Image();
    Image out(kPicW, kPicH, 0xff000000u);
    for (int y = 0; y < kPicH; ++y) {
        const int y0 = y * full.height / kPicH, y1 = (std::max)(y0 + 1, (y + 1) * full.height / kPicH);
        for (int x = 0; x < kPicW; ++x) {
            const int x0 = x * full.width / kPicW, x1 = (std::max)(x0 + 1, (x + 1) * full.width / kPicW);
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx) {
                    const uint32_t c = full.at(xx, yy);
                    r += (c >> 16) & 255;
                    g += (c >> 8) & 255;
                    b += c & 255;
                    ++n;
                }
            out.at(x, y) = 0xff000000u | (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    }
    return out;
}

void SavePicture::take(double now, const Image& frame) {
    if (!wants(now) || frame.empty()) return;
    image_ = SaveStore::thumbnail(frame);
    time_ = now;
}

void SavePicture::forget() {
    image_ = Image();
    time_ = -10;
}

}  // namespace sacred
