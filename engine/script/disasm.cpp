#include "script/disasm.h"

#include <cstdio>

#include "script/opcodes.h"

namespace sacred::script {
namespace {

// Zeichenkette mit Anführungszeichen; Steuerzeichen und Bytes ab 0x80 als \xNN, damit die Konsole lesbar bleibt.
void append_quoted(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
            out += char(c);
        } else {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\x%02X", c);
            out += buf;
        }
    }
    out += '"';
}

void append_num(std::string& out, int32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d", v);
    out += buf;
}

}  // namespace

std::string format_operand(const Operand& o) {
    char head[8];
    std::snprintf(head, sizeof(head), "%02X", o.tag);
    std::string out = head;
    if (o.kind == TagKind::Marker) return out;
    out += ':';
    switch (o.kind) {
        case TagKind::Position:
            if (o.named) {
                out += '@';
                append_quoted(out, o.s);
                return out;
            }
            break;
        case TagKind::VarNum:
        case TagKind::I32OrRef:
        case TagKind::Ref:
            if (o.named) {
                out += '$';
                append_quoted(out, o.s);
                return out;
            }
            break;
        default:
            break;
    }
    bool any = false;
    if (o.count == 1) {
        append_num(out, o.v[0]);
        any = true;
    } else if (o.count > 1) {
        out += '(';
        for (int i = 0; i < o.count; ++i) {
            if (i) out += ',';
            append_num(out, o.v[i]);
        }
        out += ')';
        any = true;
    }
    const bool has_text = o.kind == TagKind::Str || o.kind == TagKind::Str2 || o.kind == TagKind::I32Str ||
                          o.kind == TagKind::Expr || (o.kind == TagKind::U8OptStr && o.v[0] == 1);
    if (has_text) {
        if (any) out += ',';
        append_quoted(out, o.s);
    }
    if (o.has_s2) {
        out += ',';
        append_quoted(out, o.s2);
    }
    if (o.truncated) out += "!abgeschnitten";
    return out;
}

std::string format_record(const Record& r) {
    std::string out = opcode_name(r.op);
    if (r.raw) {
        if (r.op == kOpDialogEntry && r.body.size == kDialogEntrySize) {
            // {i32 -1; char name[64]; i32 Funktionsindex; i32 Bild; i32 0}, OpenSacred docs/02 §7.1
            out += ' ';
            append_quoted(out, r.body.read_string(4, 64));
            out += " fn=";
            append_num(out, r.body.read<int32_t>(68));
            out += " bild=";
            append_num(out, r.body.read<int32_t>(72));
        } else if (r.op == kOpBlockSelect && r.body.size >= 2) {
            out += ' ';
            append_num(out, r.body.read<uint16_t>(0));
        } else {
            out += " roh[" + std::to_string(r.body.size) + "]";
        }
        return out;
    }
    for (const Operand& o : r.operands) {
        out += ' ';
        out += format_operand(o);
    }
    if (r.error_tag) out += " !Fehler-Tag";
    return out;
}

std::string disassemble_function(const ScriptTree& tree, int index) {
    const Vectoren& v = tree.vectoren();
    if (index < 0 || size_t(index) >= v.functions.size()) return "Funktion " + std::to_string(index) + " fehlt\n";
    const FunctionBlock& f = v.functions[size_t(index)];
    char head[160];
    std::snprintf(head, sizeof(head), "#%d @%d +%d quest=%d region=%d ", index, f.offset, f.length, f.quest,
                  f.region);
    std::string out = head;
    append_quoted(out, f.name);
    out += '\n';
    const ByteView code = tree.function_code(index);
    const size_t end = for_each_record(code, [&out](const Record& r) {
        char pos[16];
        std::snprintf(pos, sizeof(pos), "  %5u  ", r.offset);
        out += pos;
        out += format_record(r);
        out += '\n';
    });
    if (end != code.size) out += "  Rest " + std::to_string(code.size - end) + " Byte\n";
    return out;
}

std::string disassemble_stream(ByteView code, size_t max_records) {
    std::string out;
    size_t n = 0;
    for_each_record(code, [&](const Record& r) {
        ++n;
        if (max_records && n > max_records) return;
        char pos[16];
        std::snprintf(pos, sizeof(pos), "%7u  ", r.offset);
        out += pos;
        out += format_record(r);
        out += '\n';
    });
    if (max_records && n > max_records) out += "... " + std::to_string(n - max_records) + " weitere\n";
    return out;
}

}  // namespace sacred::script
