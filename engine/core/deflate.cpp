// Deflate-Packer nach RFC 1951 (https://www.rfc-editor.org/rfc/rfc1951), zlib-Rahmen nach RFC 1950. Das Gegenstück zu
// core/inflate.cpp. Nur der Block mit festen Codes (3.2.6): Literale 0 bis 143 mit 8 Bit, 144 bis 255 mit 9, 256 bis
// 279 mit 7, 280 bis 287 mit 8, Abstände mit 5 Bit. Huffman-Codes gehen mit dem höchsten Bit zuerst in den Strom, alles
// andere mit dem niedrigsten (3.1.1).
#include "core/deflate.h"

#include <algorithm>
#include <array>

namespace sacred {
namespace {

constexpr size_t kWindow = 32768;
constexpr size_t kMinMatch = 3, kMaxMatch = 258;
constexpr int kHashBits = 15;

constexpr std::array<uint16_t, 29> kLengthBase = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<uint8_t, 29> kLengthExtra = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                  2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<uint16_t, 30> kDistBase = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                                33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                                1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<uint8_t, 30> kDistExtra = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                                6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    // Wert mit dem niedrigsten Bit zuerst (Längen-Zusatzbits, Kopf des Blocks).
    void bits(uint32_t v, int n) {
        buf_ |= uint64_t(v) << count_;
        count_ += n;
        flush();
    }
    // Huffman-Code: höchstes Bit zuerst.
    void code(uint32_t v, int n) {
        uint32_t r = 0;
        for (int i = 0; i < n; ++i) r |= ((v >> i) & 1u) << (n - 1 - i);
        bits(r, n);
    }
    void finish() {
        if (count_ > 0) out_.push_back(uint8_t(buf_));
        buf_ = 0;
        count_ = 0;
    }

private:
    void flush() {
        while (count_ >= 8) {
            out_.push_back(uint8_t(buf_));
            buf_ >>= 8;
            count_ -= 8;
        }
    }
    std::vector<uint8_t>& out_;
    uint64_t buf_ = 0;
    int count_ = 0;
};

void literal_or_length(BitWriter& w, uint32_t sym) {
    if (sym < 144)
        w.code(0x30 + sym, 8);
    else if (sym < 256)
        w.code(0x190 + (sym - 144), 9);
    else if (sym < 280)
        w.code(sym - 256, 7);
    else
        w.code(0xC0 + (sym - 280), 8);
}

void put_match(BitWriter& w, size_t length, size_t distance) {
    size_t li = kLengthBase.size() - 1;
    while (kLengthBase[li] > length) --li;
    literal_or_length(w, uint32_t(257 + li));
    if (kLengthExtra[li]) w.bits(uint32_t(length - kLengthBase[li]), kLengthExtra[li]);
    size_t di = kDistBase.size() - 1;
    while (kDistBase[di] > distance) --di;
    w.code(uint32_t(di), 5);
    if (kDistExtra[di]) w.bits(uint32_t(distance - kDistBase[di]), kDistExtra[di]);
}

uint32_t adler32(ByteView in) {
    uint32_t a = 1, b = 0;
    size_t i = 0;
    while (i < in.size) {
        const size_t n = std::min<size_t>(in.size - i, 5552);  // so viele Bytes, bis nichts überläuft
        for (size_t k = 0; k < n; ++k) {
            a += in.data[i + k];
            b += a;
        }
        a %= 65521;
        b %= 65521;
        i += n;
    }
    return (b << 16) | a;
}

}  // namespace

std::vector<uint8_t> zlib_compress(ByteView in, int max_chain) {
    std::vector<uint8_t> out;
    out.reserve(in.size / 3 + 64);
    out.push_back(0x78);
    out.push_back(0xDA);
    BitWriter w(out);
    w.bits(1, 1);  // letzter Block
    w.bits(1, 2);  // feste Codes

    const uint8_t* d = in.data;
    const size_t n = in.size;
    const int32_t none = -1;
    std::vector<int32_t> head(size_t(1) << kHashBits, none);
    std::vector<int32_t> prev(n > 0 ? n : 1, none);
    auto hash = [&](size_t i) {
        return (uint32_t(d[i]) * 506832829u ^ uint32_t(d[i + 1]) * 2654435761u ^ uint32_t(d[i + 2]) * 40503u) >>
               (32 - kHashBits);
    };
    auto insert = [&](size_t i) {
        if (i + kMinMatch > n) return;
        const uint32_t h = hash(i);
        prev[i] = head[h];
        head[h] = int32_t(i);
    };

    size_t i = 0;
    while (i < n) {
        size_t best = 0, best_dist = 0;
        if (i + kMinMatch <= n) {
            const size_t limit = std::min(kMaxMatch, n - i);
            int32_t cand = head[hash(i)];
            for (int chain = 0; cand != none && chain < max_chain; ++chain) {
                const size_t c = size_t(cand);
                if (i - c > kWindow) break;
                size_t len = 0;
                while (len < limit && d[c + len] == d[i + len]) ++len;
                if (len > best) {
                    best = len;
                    best_dist = i - c;
                    if (len == limit) break;
                }
                cand = prev[c];
            }
        }
        if (best >= kMinMatch) {
            put_match(w, best, best_dist);
            for (size_t k = 0; k < best; ++k) insert(i + k);
            i += best;
        } else {
            literal_or_length(w, d[i]);
            insert(i);
            ++i;
        }
    }
    literal_or_length(w, 256);  // Ende des Blocks
    w.finish();
    const uint32_t adler = adler32(in);
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(adler >> s));
    return out;
}

}  // namespace sacred
