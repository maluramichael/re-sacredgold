#include "game/shared_chest.h"

#include <windows.h>

#include <algorithm>
#include <exception>
#include <set>
#include <stdexcept>

#include "core/file.h"
#include "game/save_io.h"

namespace sacred::game {
namespace {

constexpr uint32_t kMagic = 0x48435352u;  // "RSCH"
constexpr uint32_t kVersion = 1;
constexpr size_t kHeadBytes = 6 * 4;  // Kennung, Version, Breite, Höhe, nächste Nummer, Zahl der Gegenstände
constexpr size_t kEntryMin = 4 + 4 + 4 + kItemMin;
constexpr size_t kCrcBytes = 4;

[[noreturn]] void bad(const char* what) {
    throw std::runtime_error(what);
}

// Die Dateien neben der Datei dürfen die Truhe nie halb zurücklassen: Hilfsdatei, dann umbenennen. WRITE_THROUGH:
// erst zurück, wenn die Umbenennung auf der Platte steht (wie SaveStore::write).
bool write_atomic(const std::string& path, const std::vector<uint8_t>& bytes) {
    try {
        const std::string tmp = path + ".tmp";
        write_file(tmp, bytes);
        if (MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileA(tmp.c_str());
        return false;
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace

bool shared_chest_active(bool setting, const ChestGate& where) {
    return setting && !where.original_mode && !where.autopilot && !where.multiplayer_guest;
}

std::string shared_chest_path(const std::string& ini_path) {
    const size_t cut = ini_path.find_last_of("\\/");
    return cut == std::string::npos ? std::string(kChestFileName) : path_join(ini_path.substr(0, cut), kChestFileName);
}

SharedChest::SharedChest() = default;

const ChestItem* SharedChest::find(uint32_t serial) const {
    for (const ChestItem& c : items_)
        if (c.serial == serial) return &c;
    return nullptr;
}

bool SharedChest::has_room(const InventoryItem& it) const {
    int x = 0, y = 0;
    return grid_.find_free(it.size, x, y);
}

uint32_t SharedChest::add(InventoryItem it) {
    if (next_serial_ == 0) return 0;  // 2^32 Nummern aufgebraucht: nichts mehr einlegen
    it.id = 0;
    int x = 0, y = 0;
    if (!grid_.add(next_serial_, it.size, &x, &y)) return 0;
    ChestItem c;
    c.serial = next_serial_++;
    c.x = x;
    c.y = y;
    c.item = std::move(it);
    items_.push_back(std::move(c));
    dirty_ = true;
    return items_.back().serial;
}

bool SharedChest::take(uint32_t serial, InventoryItem* out) {
    const auto it = std::find_if(items_.begin(), items_.end(), [&](const ChestItem& c) { return c.serial == serial; });
    if (it == items_.end()) return false;
    if (out) *out = it->item;
    grid_.remove(serial);
    items_.erase(it);
    dirty_ = true;
    return true;
}

std::vector<uint8_t> SharedChest::encode() const {
    SaveWriter w;
    w.u32(kMagic);
    w.u32(kVersion);
    w.u32(uint32_t(kChestWidth));
    w.u32(uint32_t(kChestHeight));
    w.u32(next_serial_);
    w.count(items_.size());
    for (const ChestItem& c : items_) {
        w.u32(c.serial);
        w.i32(c.x);
        w.i32(c.y);
        InventoryItem it = c.item;
        it.id = 0;
        write_item(w, it);
    }
    std::vector<uint8_t> out = w.take();
    const uint32_t crc = save_crc32(out.data(), out.size());
    SaveWriter tail;
    tail.u32(crc);
    out.insert(out.end(), tail.data().begin(), tail.data().end());
    return out;
}

bool SharedChest::decode(ByteView data, std::string* error) {
    try {
        if (data.size < kHeadBytes + kCrcBytes) bad("Datei der gemeinsamen Truhe ist abgeschnitten");
        SaveReader tail(data.sub(data.size - kCrcBytes, kCrcBytes));
        if (tail.u32() != save_crc32(data.data, data.size - kCrcBytes))
            bad("Prüfsumme der gemeinsamen Truhe stimmt nicht");
        SaveReader r(data.sub(0, data.size - kCrcBytes));
        if (r.u32() != kMagic) bad("Das ist keine Datei der gemeinsamen Truhe");
        if (r.u32() != kVersion) bad("Version der gemeinsamen Truhe unbekannt");
        if (r.u32() != uint32_t(kChestWidth) || r.u32() != uint32_t(kChestHeight)) bad("Raster der Truhe passt nicht");
        const uint32_t next = r.u32();
        const size_t n = r.count(kEntryMin);
        SharedChest fresh;
        std::set<uint32_t> seen;
        for (size_t i = 0; i < n; ++i) {
            ChestItem c;
            c.serial = r.u32();
            c.x = r.i32();
            c.y = r.i32();
            c.item = read_item(r);
            c.item.id = 0;
            if (c.serial == 0 || c.serial >= next || !seen.insert(c.serial).second)
                bad("Seriennummer der Truhe ungültig");
            if (!fresh.grid_.place(c.serial, c.x, c.y, c.item.size))
                bad("Gegenstand der Truhe liegt außerhalb oder doppelt");
            fresh.items_.push_back(std::move(c));
        }
        r.expect_end();
        fresh.next_serial_ = next;
        *this = std::move(fresh);
        dirty_ = false;
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool SharedChest::load(const std::string& path, std::string* error) {
    *this = SharedChest();
    if (!file_exists(path)) return true;
    std::string why;
    try {
        const std::vector<uint8_t> bytes = read_file(path);
        if (decode(ByteView(bytes.data(), bytes.size()), &why)) return true;
    } catch (const std::exception& e) {
        why = e.what();
    }
    // Nie über eine Datei schreiben, die nicht lesbar ist: zur Seite legen, damit nichts verloren geht.
    const std::string aside = path + ".defekt";
    MoveFileExA(path.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING);
    *this = SharedChest();
    if (error) *error = why;
    return false;
}

bool SharedChest::save(const std::string& path) {
    if (!write_atomic(path, encode())) return false;
    dirty_ = false;
    return true;
}

}  // namespace sacred::game
