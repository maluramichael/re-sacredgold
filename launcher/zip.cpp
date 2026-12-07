#include "zip.h"

#include <windows.h>

#include <algorithm>
#include <stdexcept>

#include "core/bytes.h"
#include "core/file.h"
#include "core/image_file.h"
#include "core/inflate.h"

namespace sacred::launcher {
namespace {

// Kennungen laut APPNOTE 4.3.7, 4.3.12, 4.3.16 (little-endian "PK\3\4", "PK\1\2", "PK\5\6").
constexpr uint32_t kLocalSig = 0x04034b50;
constexpr uint32_t kCentralSig = 0x02014b50;
constexpr uint32_t kEndSig = 0x06054b50;
constexpr size_t kEndSize = 22;
constexpr size_t kCentralSize = 46;
constexpr size_t kLocalSize = 30;
// Größter Eintrag, den der Launcher entpackt (32-Bit-Prozess, alles im Speicher): 512 MB.
constexpr uint32_t kMaxEntry = 512u << 20;

std::string to_utf8(const std::string& raw, bool utf8) {
    if (utf8) return raw;
    bool ascii = true;
    for (char c : raw)
        if (static_cast<unsigned char>(c) >= 0x80) ascii = false;
    if (ascii || raw.empty()) return raw;
    // Ohne Bit 11 ist der Name in Codepage 437 (APPNOTE Anhang D).
    const int wn = MultiByteToWideChar(437, 0, raw.data(), int(raw.size()), nullptr, 0);
    std::wstring w(size_t(wn), L'\0');
    MultiByteToWideChar(437, 0, raw.data(), int(raw.size()), &w[0], wn);
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::string upper_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// Windows-Gerätenamen gelten mit jeder Endung ("nul.txt" öffnet das Gerät NUL).
bool is_device_name(const std::string& part) {
    std::string stem = upper_ascii(part.substr(0, part.find('.')));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    static const char* const kNames[] = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"};
    for (const char* n : kNames)
        if (stem == n) return true;
    if (stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) && stem[3] >= '0' &&
        stem[3] <= '9')
        return true;
    return false;
}

}  // namespace

bool safe_zip_path(const std::string& name, std::string* clean) {
    if (name.empty()) return false;
    std::string s = name;
    for (char& c : s)
        if (c == '\\') c = '/';
    if (s[0] == '/') return false;  // absolut oder UNC ("//server")
    std::string out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t end = s.find('/', pos);
        if (end == std::string::npos) end = s.size();
        const std::string part = s.substr(pos, end - pos);
        pos = end + 1;
        if (part.empty() || part == ".") continue;
        if (part == "..") return false;
        for (char c : part) {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u < 0x20 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
                return false;
        }
        // Windows schneidet Punkte und Leerzeichen am Ende ab: "..." oder ".. " wäre sonst ein verkleidetes "..".
        if (part.find_last_not_of(". ") == std::string::npos) return false;
        if (part.back() == '.' || part.back() == ' ') return false;
        if (is_device_name(part)) return false;
        if (!out.empty()) out += '/';
        out += part;
    }
    if (out.empty()) return false;
    *clean = out;
    return true;
}

ZipReader::ZipReader(const std::string& path) : file_(new RandomAccessFile(path)) {
    const uint64_t size = file_->size();
    if (size < kEndSize) throw std::runtime_error(path + ": kein ZIP (zu kurz)");
    if (size > 0xFFFFFFFFull) throw std::runtime_error(path + ": größer als 4 GB (ZIP64 wird nicht unterstützt)");
    // Ende des zentralen Verzeichnisses: die letzten 22 Byte plus höchstens 65.535 Byte Kommentar rückwärts absuchen.
    const size_t tail_len = size_t(std::min<uint64_t>(size, kEndSize + 0xFFFF));
    const std::vector<uint8_t> tail = file_->read_at(size - tail_len, tail_len);
    const ByteView tv(tail.data(), tail.size());
    size_t end_pos = std::string::npos;
    for (size_t i = tail_len - kEndSize + 1; i-- > 0;) {
        if (tv.read<uint32_t>(i) == kEndSig && i + kEndSize + tv.read<uint16_t>(i + 20) <= tail_len) {
            end_pos = i;
            break;
        }
    }
    if (end_pos == std::string::npos) throw std::runtime_error(path + ": kein ZIP (Ende des Verzeichnisses fehlt)");
    ByteReader er(tv, end_pos + 4);
    const uint16_t disk = er.u16(), cd_disk = er.u16(), count_here = er.u16(), count = er.u16();
    const uint32_t cd_size = er.u32(), cd_offset = er.u32();
    if (count == 0xFFFF || cd_size == 0xFFFFFFFFu || cd_offset == 0xFFFFFFFFu)
        throw std::runtime_error(path + ": ZIP64 wird nicht unterstützt");
    if (disk != 0 || cd_disk != 0 || count_here != count)
        throw std::runtime_error(path + ": Archiv aus mehreren Teilen wird nicht unterstützt");
    if (uint64_t(cd_offset) + cd_size > size)
        throw std::runtime_error(path + ": zentrales Verzeichnis außerhalb der Datei");

    const std::vector<uint8_t> cd = file_->read_at(cd_offset, cd_size);
    const ByteView cv(cd.data(), cd.size());
    ByteReader r(cv);
    for (uint32_t i = 0; i < count; ++i) {
        if (r.remaining() < kCentralSize || r.u32() != kCentralSig)
            throw std::runtime_error(path + ": Eintrag " + std::to_string(i) + " im zentralen Verzeichnis kaputt");
        ZipEntry e;
        const uint16_t made_by = r.u16();
        r.u16();  // benötigte Version
        e.flags = r.u16();
        e.method = r.u16();
        r.u32();  // Zeit und Datum
        e.crc = r.u32();
        e.packed_size = r.u32();
        e.size = r.u32();
        const uint16_t name_len = r.u16(), extra_len = r.u16(), comment_len = r.u16();
        r.u16();  // Startteil
        r.u16();  // interne Attribute
        const uint32_t ext_attr = r.u32();
        e.local_offset = r.u32();
        e.name = to_utf8(r.chars(name_len), (e.flags & 0x0800) != 0);
        r.skip(extra_len);
        r.skip(comment_len);
        if (e.packed_size == 0xFFFFFFFFu || e.size == 0xFFFFFFFFu || e.local_offset == 0xFFFFFFFFu)
            throw std::runtime_error(path + ": ZIP64 wird nicht unterstützt (" + e.name + ")");
        e.directory = !e.name.empty() && (e.name.back() == '/' || e.name.back() == '\\');
        // Erzeugt unter Unix (APPNOTE 4.4.2: oberes Byte 3): die oberen 16 Bit der externen Attribute sind st_mode.
        e.symlink = (made_by >> 8) == 3 && ((ext_attr >> 16) & 0xF000) == 0xA000;
        entries_.push_back(e);
    }
}

ZipReader::~ZipReader() = default;

std::vector<uint8_t> ZipReader::read(const ZipEntry& e) const {
    if (e.flags & 0x0001) throw std::runtime_error(e.name + ": verschlüsselt, wird nicht unterstützt");
    if (e.method != 0 && e.method != 8)
        throw std::runtime_error(e.name + ": Packverfahren " + std::to_string(e.method) + " wird nicht unterstützt");
    if (e.size > kMaxEntry || e.packed_size > kMaxEntry)
        throw std::runtime_error(e.name + ": Eintrag größer als 512 MB");
    const std::vector<uint8_t> head = file_->read_at(e.local_offset, kLocalSize);
    const ByteView hv(head.data(), head.size());
    if (hv.read<uint32_t>(0) != kLocalSig) throw std::runtime_error(e.name + ": lokaler Kopf fehlt");
    const uint64_t data_offset = uint64_t(e.local_offset) + kLocalSize + hv.read<uint16_t>(26) + hv.read<uint16_t>(28);
    if (data_offset + e.packed_size > file_->size()) throw std::runtime_error(e.name + ": Daten außerhalb der Datei");
    std::vector<uint8_t> packed = file_->read_at(data_offset, e.packed_size);
    std::vector<uint8_t> out;
    if (e.method == 0) {
        if (e.packed_size != e.size) throw std::runtime_error(e.name + ": Größen passen nicht");
        out = std::move(packed);
    } else {
        out = inflate_raw(ByteView(packed.data(), packed.size()), e.size);
    }
    if (out.size() != e.size)
        throw std::runtime_error(e.name + ": entpackt " + std::to_string(out.size()) + " statt " +
                                 std::to_string(e.size) + " Byte");
    if (crc32_iso(out.data(), out.size()) != e.crc) throw std::runtime_error(e.name + ": CRC-32 falsch");
    return out;
}

}  // namespace sacred::launcher
