#include "net/wire.h"

#include <cstring>

namespace sacred::net {

void PacketWriter::u16(uint16_t v) {
    u8(uint8_t(v));
    u8(uint8_t(v >> 8));
}

void PacketWriter::u32(uint32_t v) {
    u16(uint16_t(v));
    u16(uint16_t(v >> 16));
}

void PacketWriter::u64(uint64_t v) {
    u32(uint32_t(v));
    u32(uint32_t(v >> 32));
}

void PacketWriter::f32(float v) {
    uint32_t u = 0;
    std::memcpy(&u, &v, 4);
    u32(u);
}

void PacketWriter::bytes(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    buf_.insert(buf_.end(), b, b + n);
}

void PacketWriter::str(const std::string& s, size_t max_bytes) {
    if (max_bytes > 255) max_bytes = 255;
    const std::string t = utf8_truncate(s, max_bytes);
    u8(uint8_t(t.size()));
    bytes(t.data(), t.size());
}

void PacketWriter::pad_to(size_t n) {
    if (buf_.size() < n) buf_.resize(n, 0);
}

bool PacketReader::need(size_t n) {
    if (!ok_ || n_ - pos_ < n) {
        ok_ = false;
        return false;
    }
    return true;
}

uint8_t PacketReader::u8() {
    if (!need(1)) return 0;
    return p_[pos_++];
}

uint16_t PacketReader::u16() {
    if (!need(2)) return 0;
    const uint16_t v = uint16_t(p_[pos_] | (p_[pos_ + 1] << 8));
    pos_ += 2;
    return v;
}

uint32_t PacketReader::u32() {
    if (!need(4)) return 0;
    const uint32_t v = uint32_t(p_[pos_]) | (uint32_t(p_[pos_ + 1]) << 8) | (uint32_t(p_[pos_ + 2]) << 16) |
                       (uint32_t(p_[pos_ + 3]) << 24);
    pos_ += 4;
    return v;
}

uint64_t PacketReader::u64() {
    const uint64_t lo = u32();
    const uint64_t hi = u32();
    return lo | (hi << 32);
}

float PacketReader::f32() {
    const uint32_t u = u32();
    float v = 0;
    std::memcpy(&v, &u, 4);
    return v;
}

bool PacketReader::bytes(void* out, size_t n) {
    if (!need(n)) return false;
    std::memcpy(out, p_ + pos_, n);
    pos_ += n;
    return true;
}

std::string PacketReader::str(size_t max_bytes) {
    const size_t len = u8();
    if (!ok_) return std::string();
    if (len > max_bytes || !need(len)) {
        ok_ = false;
        return std::string();
    }
    std::string s(reinterpret_cast<const char*>(p_ + pos_), len);
    pos_ += len;
    return s;
}

void PacketReader::skip(size_t n) {
    if (need(n)) pos_ += n;
}

std::string utf8_truncate(const std::string& s, size_t max_bytes) {
    if (s.size() <= max_bytes) return s;
    size_t cut = max_bytes;
    // Folgebytes (10xxxxxx) gehören zum Zeichen davor: bis zum Anfang eines Zeichens zurückgehen.
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
    return s.substr(0, cut);
}

std::string clean_text(const std::string& s, size_t max_bytes) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c >= 0x20 && c != 0x7F) out += char(c);
            ++i;
            continue;
        }
        // Länge der Folge aus dem ersten Byte; nur gültige Folgen ohne überlange Formen bleiben.
        size_t len = 0;
        if ((c & 0xE0) == 0xC0 && c >= 0xC2)
            len = 2;
        else if ((c & 0xF0) == 0xE0)
            len = 3;
        else if ((c & 0xF8) == 0xF0 && c <= 0xF4)
            len = 4;
        bool ok = len > 0 && i + len <= s.size();
        for (size_t k = 1; ok && k < len; ++k) ok = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (ok) {
            out.append(s, i, len);
            i += len;
        } else {
            out += '?';
            ++i;
        }
    }
    size_t a = 0, b = out.size();
    while (a < b && out[a] == ' ') ++a;
    while (b > a && out[b - 1] == ' ') --b;
    return utf8_truncate(out.substr(a, b - a), max_bytes);
}

uint32_t fnv1a(const void* p, size_t n, uint32_t h) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

}  // namespace sacred::net
