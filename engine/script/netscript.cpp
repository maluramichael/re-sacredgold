#include "script/netscript.h"

#include <array>
#include <stdexcept>

namespace sacred::script {
namespace {

// Tag-Tabelle der GOG-Exe nach OpenSacred docs/re/netscript.md "Handlers" (Leser 0x472BC0, Bytetabelle 0x4755D4,
// Sprungtabelle 0x475534). Eigene Umsetzung als Liste je Breite.
std::array<TagKind, 256> build_tag_table() {
    std::array<TagKind, 256> t{};
    for (auto& k : t) k = TagKind::Error;
    const auto set = [&t](std::initializer_list<int> tags, TagKind k) {
        for (int x : tags) t[static_cast<size_t>(x)] = k;
    };
    // Marken ohne Nutzlast (Standard-Handler 0x474C47) und 71 (0x474C52).
    set({0x06, 0x07, 0x08, 0x0E, 0x0F, 0x10, 0x12, 0x13, 0x14, 0x1A, 0x1B, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2B,
         0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x39, 0x3F, 0x42, 0x43, 0x44, 0x45, 0x46, 0x4C, 0x4E, 0x4F,
         0x50, 0x51, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x61, 0x62, 0x64, 0x65, 0x66, 0x70, 0x72, 0x74, 0x78, 0x7B,
         0x7C, 0x80, 0x85, 0x8A, 0x8D, 0x8E, 0x91, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9E, 0xA0, 0xA1, 0x71},
        TagKind::Marker);
    set({0x28, 0x8B}, TagKind::U8);
    set({0x03, 0x0A, 0x6B, 0x6C, 0x9B, 0x9C, 0x93}, TagKind::U16);
    set({0x84}, TagKind::U16x2);
    set({0x15}, TagKind::U16x4);
    set({0x02, 0x11, 0x36, 0x75, 0x1C, 0x53, 0x54, 0x55, 0x56, 0x57, 0x86, 0x1D, 0x3B, 0x73, 0x7E, 0x7F, 0x8C,
         0x90},
        TagKind::I32);
    set({0x33, 0x87, 0x88, 0x89, 0x34, 0x79}, TagKind::I32x2);
    set({0x19, 0x20, 0x2A, 0x4D, 0x35}, TagKind::I32x3);
    set({0x3D}, TagKind::I32x4);
    set({0x01, 0x29, 0x63, 0x68, 0x69, 0x6A, 0x9D, 0x05, 0x09, 0x41, 0x60, 0x83, 0x16, 0x1E, 0x3E, 0x77, 0x81,
         0x82, 0x40, 0x95, 0x47, 0x52, 0x7D, 0x8F, 0x67},
        TagKind::Str);
    set({0x3A, 0x92}, TagKind::Str2);
    set({0x6F, 0x7A}, TagKind::I32Str);
    set({0x48, 0x49, 0x4A, 0x5D, 0x5E, 0x6D, 0x6E}, TagKind::Expr);
    set({0x04, 0x0C, 0x0D, 0x3C}, TagKind::Position);
    set({0x0B, 0x38, 0x5F}, TagKind::VarNum);
    set({0x37, 0x4B}, TagKind::U8OptStr);
    set({0x1F}, TagKind::I32OrRef);
    set({0x9F}, TagKind::Ref);
    // 00, 17, 18, 21, 22, 76, 94 und A2-FF bleiben Error.
    return t;
}

const std::array<TagKind, 256>& tag_table() {
    static const std::array<TagKind, 256> t = build_tag_table();
    return t;
}

// Liest Operanden innerhalb [pos, end) einer Datei. Nutzlasten dürfen über end hinaus lesen (wie das Original aus
// seinem Kopierpuffer), aber nie über das Dateiende; was fehlt, bleibt 0 und markiert den Operanden.
class OperandReader {
public:
    OperandReader(ByteView file, size_t pos, size_t end) : f_(file), pos_(pos), end_(end) {}

    size_t pos() const { return pos_; }

    int32_t i32(Operand& o) {
        if (pos_ + 4 > end_) {
            o.truncated = true;
            pos_ += 4;
            return 0;
        }
        const int32_t v = f_.read<int32_t>(pos_);
        pos_ += 4;
        return v;
    }
    uint32_t peek_u32() const { return pos_ + 4 <= end_ ? f_.read<uint32_t>(pos_) : 0; }
    uint16_t u16(Operand& o) {
        if (pos_ + 2 > end_) {
            o.truncated = true;
            pos_ += 2;
            return 0;
        }
        const uint16_t v = f_.read<uint16_t>(pos_);
        pos_ += 2;
        return v;
    }
    uint8_t u8(Operand& o) {
        if (pos_ + 1 > end_) {
            o.truncated = true;
            pos_ += 1;
            return 0;
        }
        return f_.read<uint8_t>(pos_++);
    }
    uint8_t peek_u8() const { return pos_ < end_ ? f_.read<uint8_t>(pos_) : 0; }
    std::string cstr(Operand& o) {
        size_t n = 0;
        while (pos_ + n < end_ && f_.data[pos_ + n] != 0) ++n;
        std::string s(reinterpret_cast<const char*>(f_.data + pos_), n);
        if (pos_ + n >= end_) {
            o.truncated = true;
            pos_ = end_;
        } else {
            pos_ += n + 1;
        }
        return s;
    }
    bool at_ref_marker() const {
        static const uint8_t kRef[5] = {0x9F, 0xEF, 0xBE, 0xED, 0xFE};
        if (pos_ + 5 > end_) return false;
        for (size_t i = 0; i < 5; ++i)
            if (f_.data[pos_ + i] != kRef[i]) return false;
        return true;
    }
    void skip(size_t n) { pos_ += n; }

private:
    ByteView f_;
    size_t pos_;
    size_t end_;
};

void read_operand(OperandReader& r, uint8_t tag, TagKind kind, Operand& o) {
    o.tag = tag;
    o.kind = kind;
    switch (kind) {
        case TagKind::Error:
        case TagKind::Marker:
            break;
        case TagKind::U8:
            o.v[0] = r.u8(o);
            o.count = 1;
            break;
        case TagKind::U16:
            o.v[0] = r.u16(o);
            o.count = 1;
            break;
        case TagKind::U16x2:
            for (int i = 0; i < 2; ++i) o.v[i] = r.u16(o);
            o.count = 2;
            break;
        case TagKind::U16x4:
            for (int i = 0; i < 4; ++i) o.v[i] = r.u16(o);
            o.count = 4;
            break;
        case TagKind::I32:
            o.v[0] = r.i32(o);
            o.count = 1;
            break;
        case TagKind::I32x2:
            for (int i = 0; i < 2; ++i) o.v[i] = r.i32(o);
            o.count = 2;
            break;
        case TagKind::I32x3:
            for (int i = 0; i < 3; ++i) o.v[i] = r.i32(o);
            o.count = 3;
            break;
        case TagKind::I32x4:
            for (int i = 0; i < 4; ++i) o.v[i] = r.i32(o);
            o.count = 4;
            break;
        case TagKind::Str:
            o.s = r.cstr(o);
            break;
        case TagKind::Str2:
            o.s = r.cstr(o);
            o.s2 = r.cstr(o);
            o.has_s2 = true;
            break;
        case TagKind::I32Str:
            o.v[0] = r.i32(o);
            o.count = 1;
            o.s = r.cstr(o);
            break;
        case TagKind::Expr:
            // 0x473C48: i32, Name; ist das i32 negativ und das nächste Byte nicht 0, folgt ein Ausdruck, dessen Wert
            // (über die Variablen) das i32 ersetzt.
            o.v[0] = r.i32(o);
            o.count = 1;
            o.s = r.cstr(o);
            if (o.v[0] < 0 && r.peek_u8() != 0) {
                o.s2 = r.cstr(o);
                o.has_s2 = true;
            }
            break;
        case TagKind::Position:
            if (r.peek_u32() == kPositionNameSentinel) {
                r.skip(4);
                o.named = true;
                o.s = r.cstr(o);
            } else {
                for (int i = 0; i < 3; ++i) o.v[i] = r.i32(o);
                o.count = 3;
            }
            break;
        case TagKind::VarNum: {
            const int32_t v = r.i32(o);
            if (static_cast<uint32_t>(v) == kVariableNameSentinel) {
                o.named = true;
                o.s = r.cstr(o);
            } else {
                o.v[0] = v;
                o.count = 1;
            }
            break;
        }
        case TagKind::U8OptStr:
            o.v[0] = r.u8(o);
            o.count = 1;
            if (o.v[0] == 1) o.s = r.cstr(o);
            break;
        case TagKind::I32OrRef:
            // 0x4749AC: i32 oder ein Variablenverweis an seiner Stelle (kommt in 2.28 nicht vor).
            if (r.at_ref_marker()) {
                r.skip(5);
                o.named = true;
                o.s = r.cstr(o);
            } else {
                o.v[0] = r.i32(o);
                o.count = 1;
            }
            break;
        case TagKind::Ref:
            // 0x4754A7: der Verweis beginnt am Tag selbst, es folgen EF BE ED FE und der Name.
            r.skip(4);
            o.named = true;
            o.s = r.cstr(o);
            break;
    }
}

}  // namespace

TagKind tag_kind(uint8_t tag) { return tag_table()[tag]; }

const Operand* Record::find(uint8_t tag) const {
    for (const Operand& o : operands)
        if (o.tag == tag) return &o;
    return nullptr;
}

const Operand* Record::find_last(uint8_t tag) const {
    for (auto it = operands.rbegin(); it != operands.rend(); ++it)
        if (it->tag == tag) return &*it;
    return nullptr;
}

size_t Record::count(uint8_t tag) const {
    size_t n = 0;
    for (const Operand& o : operands)
        if (o.tag == tag) ++n;
    return n;
}

bool peek_header(ByteView file, size_t offset, uint16_t& op, uint16_t& length) {
    if (offset > file.size || file.size - offset < 4) return false;
    op = file.read<uint16_t>(offset);
    length = file.read<uint16_t>(offset + 2);
    return true;
}

void decode_record(ByteView file, size_t offset, Record& out) {
    uint16_t op = 0, len = 0;
    if (!peek_header(file, offset, op, len) || len < 4 || offset + len > file.size)
        throw std::runtime_error("NetScript: kaputter Datensatzkopf bei " + std::to_string(offset));
    out.op = op;
    out.length = len;
    out.offset = static_cast<uint32_t>(offset);
    out.operands.clear();
    out.body = file.sub(offset + 4, len - 4u);
    out.raw = false;
    out.truncated = false;
    out.error_tag = false;
    if (op == kOpDialogEntry || op == kOpBlockSelect) {
        out.raw = true;
        return;
    }
    const size_t end = offset + len;
    // Operanden dürfen bis zum Dateiende lesen; abgeschnittene Nutzlasten werden markiert (OperandReader).
    OperandReader r(file, offset + 4, file.size);
    while (r.pos() < end) {
        const uint8_t tag = file.read<uint8_t>(r.pos());
        r.skip(1);
        const TagKind k = tag_kind(tag);
        if (k == TagKind::Error) {
            out.error_tag = true;
            break;
        }
        out.operands.emplace_back();
        Operand& o = out.operands.back();
        // Nutzlast nie über das Datensatzende hinaus lesen: das Original liest dort Reste seines Puffers, die nicht
        // zur Datei gehören (docs/re/netscript.md "Truncated operands").
        OperandReader bounded(file, r.pos(), end);
        read_operand(bounded, tag, k, o);
        r.skip(bounded.pos() - r.pos());
        if (o.truncated) out.truncated = true;
    }
}

CodeScan scan_code(ByteView data) {
    CodeScan s;
    const size_t end = for_each_record(data, [&s](const Record& rec) {
        ++s.records;
        if (rec.op < 256)
            ++s.per_op[rec.op];
        else
            ++s.rest_ops;
        if (rec.truncated) {
            ++s.truncated;
            if (rec.op == 50) ++s.truncated_op50;
        }
        if (rec.error_tag) ++s.error_tags;
        if (rec.raw) {
            // 40: 80-Byte-Rumpf, 41: u16-Rumpf (docs/re/netscript.md "Record walker").
            const size_t want = rec.op == kOpDialogEntry ? kDialogEntrySize : 2;
            if (rec.body.size != want) ++s.inexact;
        }
    });
    s.rest = static_cast<uint32_t>(data.size - end);
    return s;
}

}  // namespace sacred::script
