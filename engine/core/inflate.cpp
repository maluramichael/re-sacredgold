// Deflate nach RFC 1951 (https://www.rfc-editor.org/rfc/rfc1951), zlib-Rahmen nach RFC 1950.
// Kanonische Huffman-Codes werden wie in RFC 1951 Abschnitt 3.2.2 aus den Codelängen gebaut.
// Codes bis 9 Bit dekodiert eine Nachschlagetabelle in einem Schritt, längere Bit für Bit über die
// Anzahl Codes je Länge (texture.pak hat 860 MB zlib-Daten, Bit für Bit allein war zu langsam).
#include "core/inflate.h"

#include <array>
#include <stdexcept>

namespace sacred {
namespace {

constexpr int kMaxBits = 15;

class BitReader {
public:
    explicit BitReader(ByteView in) : in_(in) {}

    // Bits kommen ab dem niedrigsten Bit jedes Bytes (RFC 1951 Abschnitt 3.1.1).
    uint32_t bits(int n) {
        uint32_t v = bitbuf_;
        while (bitcnt_ < n) {
            if (pos_ >= in_.size) throw std::runtime_error("inflate: Eingabe zu kurz");
            // NOLINTNEXTLINE(clang-analyzer-core.BitwiseShift): nie mehr als 15 Bit verlangt, bitcnt_ bleibt unter 32.
            v |= uint32_t(in_.data[pos_++]) << bitcnt_;
            bitcnt_ += 8;
        }
        bitbuf_ = v >> n;
        bitcnt_ -= n;
        return v & ((1u << n) - 1);
    }
    // Gespeicherte Blöcke beginnen am nächsten Byte. peek kann ganze Bytes vorausgeholt haben,
    // die gehen an die Eingabe zurück.
    void align_to_byte() {
        const int whole = bitcnt_ / 8;
        pos_ -= size_t(whole);
        bitbuf_ = 0;
        bitcnt_ = 0;
    }
    // Die nächsten n Bits ansehen, ohne sie zu verbrauchen. Am Ende der Eingabe mit Nullen aufgefüllt:
    // ein kurzer Code am Stromende darf in der Tabelle nachgeschlagen werden, drop prüft die echte Länge.
    uint32_t peek(int n) {
        while (bitcnt_ < n && pos_ < in_.size) {
            bitbuf_ |= uint32_t(in_.data[pos_++]) << bitcnt_;
            bitcnt_ += 8;
        }
        return bitbuf_ & ((1u << n) - 1);
    }
    void drop(int n) {
        if (n > bitcnt_) throw std::runtime_error("inflate: Eingabe zu kurz");
        bitbuf_ >>= n;
        bitcnt_ -= n;
    }
    uint8_t byte() {
        if (pos_ >= in_.size) throw std::runtime_error("inflate: Eingabe zu kurz");
        return in_.data[pos_++];
    }
    size_t pos() const { return pos_; }

private:
    ByteView in_;
    size_t pos_ = 0;
    uint32_t bitbuf_ = 0;
    int bitcnt_ = 0;
};

// Kanonischer Huffman-Code: count[l] = Anzahl Codes der Länge l, symbol = Symbole nach Code sortiert.
constexpr int kFastBits = 9;

struct Huffman {
    std::array<uint16_t, kMaxBits + 1> count{};
    std::array<uint16_t, 288> symbol{};
    // fast[umgekehrte kFastBits Bits] = Symbol << 4 | Codelänge, 0 = Code länger als kFastBits.
    std::array<uint16_t, 1 << kFastBits> fast{};

    void build(const uint8_t* lengths, int n) {
        count.fill(0);
        for (int i = 0; i < n; ++i) ++count[lengths[i]];
        count[0] = 0;
        // Übervolle Codes sind kaputt; unvollständige erlaubt RFC 1951 (z. B. ein einziger Distanzcode).
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left = (left << 1) - count[len];
            if (left < 0) throw std::runtime_error("inflate: übervoller Huffman-Code");
        }
        std::array<uint16_t, kMaxBits + 2> offs{};
        for (int len = 1; len <= kMaxBits; ++len) offs[len + 1] = uint16_t(offs[len] + count[len]);
        for (int i = 0; i < n; ++i)
            if (lengths[i]) symbol[offs[lengths[i]]++] = uint16_t(i);

        // Kanonische Codes je Symbol (RFC 1951 3.2.2), im Strom stehen sie vom höchsten Bit an,
        // der Bitleser liefert vom niedrigsten an: deshalb umgedreht in die Tabelle.
        fast.fill(0);
        std::array<int, kMaxBits + 2> next{};
        int code = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code = (code + count[len - 1]) << 1;
            next[len] = code;
        }
        for (int i = 0; i < n; ++i) {
            const int len = lengths[i];
            if (len == 0) continue;
            const int c = next[len]++;
            if (len > kFastBits) continue;
            int rev = 0;
            for (int b = 0; b < len; ++b) rev |= ((c >> b) & 1) << (len - 1 - b);
            for (int j = rev; j < (1 << kFastBits); j += 1 << len) fast[size_t(j)] = uint16_t((i << 4) | len);
        }
    }

    int decode(BitReader& br) const {
        const uint16_t e = fast[br.peek(kFastBits)];
        if (e) {
            br.drop(e & 15);
            return e >> 4;
        }
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= int(br.bits(1));
            const int c = count[len];
            if (code - c < first) return symbol[index + (code - first)];
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        throw std::runtime_error("inflate: ungültiger Huffman-Code");
    }
};

// Längen- und Distanztabellen aus RFC 1951 Abschnitt 3.2.5.
constexpr uint16_t kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                   31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                   2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t kDistBase[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

void inflate_codes(BitReader& br, std::vector<uint8_t>& out, const Huffman& lit, const Huffman& dist, size_t max_size) {
    for (;;) {
        if (max_size && out.size() > max_size) throw std::runtime_error("inflate: mehr Ausgabe als erlaubt");
        int sym = lit.decode(br);
        if (sym < 256) {
            out.push_back(uint8_t(sym));
        } else if (sym == 256) {
            return;
        } else {
            sym -= 257;
            if (sym >= 29) throw std::runtime_error("inflate: ungültiges Längensymbol");
            const size_t len = kLenBase[sym] + br.bits(kLenExtra[sym]);
            const int dsym = dist.decode(br);
            if (dsym >= 30) throw std::runtime_error("inflate: ungültiges Distanzsymbol");
            const size_t d = kDistBase[dsym] + br.bits(kDistExtra[dsym]);
            if (d > out.size()) throw std::runtime_error("inflate: Distanz vor dem Anfang");
            const size_t from = out.size() - d;
            for (size_t i = 0; i < len; ++i) out.push_back(out[from + i]);  // Überlappung ist erlaubt
        }
    }
}

void fixed_tables(Huffman& lit, Huffman& dist) {
    uint8_t lengths[288];
    int i = 0;
    for (; i < 144; ++i) lengths[i] = 8;
    for (; i < 256; ++i) lengths[i] = 9;
    for (; i < 280; ++i) lengths[i] = 7;
    for (; i < 288; ++i) lengths[i] = 8;
    lit.build(lengths, 288);
    for (i = 0; i < 30; ++i) lengths[i] = 5;
    dist.build(lengths, 30);
}

void dynamic_tables(BitReader& br, Huffman& lit, Huffman& dist) {
    const int nlen = int(br.bits(5)) + 257;
    const int ndist = int(br.bits(5)) + 1;
    const int ncode = int(br.bits(4)) + 4;
    if (nlen > 286 || ndist > 30) throw std::runtime_error("inflate: zu viele Codelängen");
    static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t lengths[320] = {};
    for (int i = 0; i < ncode; ++i) lengths[kOrder[i]] = uint8_t(br.bits(3));
    Huffman lencode;
    lencode.build(lengths, 19);

    int index = 0;
    while (index < nlen + ndist) {
        int sym = lencode.decode(br);
        if (sym < 16) {
            lengths[index++] = uint8_t(sym);
            continue;
        }
        uint8_t value = 0;
        int repeat = 0;
        if (sym == 16) {
            if (index == 0) throw std::runtime_error("inflate: Wiederholung ohne Vorgänger");
            value = lengths[index - 1];
            repeat = 3 + int(br.bits(2));
        } else if (sym == 17) {
            repeat = 3 + int(br.bits(3));
        } else {
            repeat = 11 + int(br.bits(7));
        }
        if (index + repeat > nlen + ndist) throw std::runtime_error("inflate: zu viele Codelängen");
        while (repeat--) lengths[index++] = value;
    }
    if (lengths[256] == 0) throw std::runtime_error("inflate: kein Blockende-Code");
    lit.build(lengths, nlen);
    dist.build(lengths + nlen, ndist);
}

uint32_t adler32(const std::vector<uint8_t>& data) {
    uint32_t a = 1, b = 0;
    size_t i = 0;
    while (i < data.size()) {
        // 5552 Bytes ohne Modulo laufen nicht über (RFC 1950, Abschnitt 9).
        const size_t end = i + 5552 < data.size() ? i + 5552 : data.size();
        for (; i < end; ++i) {
            a += data[i];
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}

std::vector<uint8_t> inflate_impl(ByteView in, size_t expected_size, size_t* consumed, size_t max_size = 0) {
    BitReader br(in);
    std::vector<uint8_t> out;
    // Deflate gives at most 1032 bytes for one: a larger size comes from a broken file.
    constexpr size_t kMostPerByte = 1032;
    out.reserve(expected_size / kMostPerByte > in.size ? 0 : expected_size);
    Huffman lit, dist;
    bool last = false;
    while (!last) {
        last = br.bits(1) != 0;
        const uint32_t type = br.bits(2);
        if (type == 0) {
            br.align_to_byte();
            const uint16_t len = uint16_t(br.byte() | (br.byte() << 8));
            const uint16_t nlen = uint16_t(br.byte() | (br.byte() << 8));
            if (len != uint16_t(~nlen)) throw std::runtime_error("inflate: gespeicherter Block mit falscher Länge");
            for (uint16_t i = 0; i < len; ++i) out.push_back(br.byte());
        } else if (type == 1) {
            fixed_tables(lit, dist);
            inflate_codes(br, out, lit, dist, max_size);
        } else if (type == 2) {
            dynamic_tables(br, lit, dist);
            inflate_codes(br, out, lit, dist, max_size);
        } else {
            throw std::runtime_error("inflate: Blocktyp 3 gibt es nicht");
        }
    }
    if (max_size && out.size() > max_size) throw std::runtime_error("inflate: mehr Ausgabe als erlaubt");
    br.align_to_byte();  // vorausgeholte ganze Bytes zurückgeben, damit pos() hinter dem Strom steht
    if (consumed) *consumed = br.pos();
    return out;
}

}  // namespace

std::vector<uint8_t> inflate_raw(ByteView in, size_t expected_size) {
    return inflate_impl(in, expected_size, nullptr);
}

std::vector<uint8_t> zlib_decompress(ByteView in, size_t expected_size, size_t max_size) {
    if (in.size < 6) throw std::runtime_error("zlib: Eingabe zu kurz");
    const uint8_t cmf = in.data[0], flg = in.data[1];
    if ((cmf & 0x0f) != 8 || ((cmf << 8) | flg) % 31 != 0 || (flg & 0x20))
        throw std::runtime_error("zlib: kein Deflate-Kopf");
    size_t used = 0;
    std::vector<uint8_t> out = inflate_impl(in.from(2), expected_size, &used, max_size);
    const size_t trailer = 2 + used;
    if (trailer + 4 <= in.size) {
        const uint32_t stored = (uint32_t(in.data[trailer]) << 24) | (uint32_t(in.data[trailer + 1]) << 16) |
                                (uint32_t(in.data[trailer + 2]) << 8) | uint32_t(in.data[trailer + 3]);
        if (stored != adler32(out)) throw std::runtime_error("zlib: Adler-32 stimmt nicht");
    }
    return out;
}

}  // namespace sacred
