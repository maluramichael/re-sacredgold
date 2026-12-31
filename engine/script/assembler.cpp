#include "script/assembler.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "script/netscript.h"
#include "script/opcodes.h"
#include "script/vectoren.h"

namespace sacred::script {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Zerlegt an Leerzeichen außerhalb von Anführungszeichen.
std::vector<std::string> tokens(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            cur += c;
            if (c == '\\' && i + 1 < line.size()) {
                cur += line[++i];
            } else if (c == '"') {
                quoted = false;
            }
            continue;
        }
        if (c == '"') {
            quoted = true;
            cur += c;
        } else if (c == ' ' || c == '\t') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// Liest ab s[pos] eine Zeichenkette in Anführungszeichen, pos danach hinter dem schließenden ".
bool read_quoted(const std::string& s, size_t& pos, std::string* out, std::string* error) {
    if (pos >= s.size() || s[pos] != '"') {
        *error = "Anführungszeichen erwartet";
        return false;
    }
    ++pos;
    std::string r;
    while (pos < s.size() && s[pos] != '"') {
        char c = s[pos++];
        if (c == '\\' && pos < s.size()) {
            const char n = s[pos++];
            if (n == 'x' && pos + 1 < s.size() + 1 && pos + 2 <= s.size() && hex_value(s[pos]) >= 0 &&
                hex_value(s[pos + 1]) >= 0) {
                c = char(hex_value(s[pos]) * 16 + hex_value(s[pos + 1]));
                pos += 2;
            } else if (n == '"' || n == '\\') {
                c = n;
            } else {
                *error = std::string("unbekanntes Escape \\") + n;
                return false;
            }
        }
        if (c == 0) {
            *error = "Nullbyte in Zeichenkette";
            return false;
        }
        r += c;
    }
    if (pos >= s.size()) {
        *error = "Zeichenkette nicht geschlossen";
        return false;
    }
    ++pos;
    *out = r;
    return true;
}

bool read_number(const std::string& s, size_t& pos, int64_t* out, std::string* error) {
    size_t start = pos;
    if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) ++pos;
    const bool hex = pos + 1 < s.size() && s[pos] == '0' && (s[pos + 1] == 'x' || s[pos + 1] == 'X');
    if (hex) pos += 2;
    const size_t digits = pos;
    while (pos < s.size() && (hex ? hex_value(s[pos]) >= 0 : is_digit(s[pos]))) ++pos;
    if (pos == digits) {
        *error = "Zahl erwartet bei \"" + s.substr(start) + "\"";
        return false;
    }
    const std::string text = s.substr(start, pos - start);
    const bool neg = text[0] == '-';
    const std::string body = (text[0] == '-' || text[0] == '+') ? text.substr(1) : text;
    const unsigned long long v =
        hex ? std::strtoull(body.c_str() + 2, nullptr, 16) : std::strtoull(body.c_str(), nullptr, 10);
    if (v > 0xFFFFFFFFull) {
        *error = "Zahl zu groß: " + text;
        return false;
    }
    *out = neg ? -static_cast<int64_t>(v) : static_cast<int64_t>(v);
    return true;
}

struct Value {
    std::vector<int64_t> numbers;
    std::vector<std::string> strings;
    bool named = false;   // @"..." oder $"..."
    char named_kind = 0;  // '@' oder '$'
};

// Wert hinter "TT:": Liste aus Zahl, (Zahl,...), "Text", durch Kommas getrennt; oder @"..."/$"...".
bool parse_value(const std::string& s, Value* v, std::string* error) {
    size_t pos = 0;
    if (!s.empty() && (s[0] == '@' || s[0] == '$')) {
        v->named = true;
        v->named_kind = s[0];
        v->strings.emplace_back();
        pos = 1;
        if (!read_quoted(s, pos, &v->strings.back(), error)) return false;
        if (pos != s.size()) {
            *error = "Rest hinter dem Namen: " + s.substr(pos);
            return false;
        }
        return true;
    }
    bool first = true;
    while (pos < s.size()) {
        if (!first) {
            if (s[pos] != ',') {
                *error = "Komma erwartet bei \"" + s.substr(pos) + "\"";
                return false;
            }
            ++pos;
        }
        first = false;
        if (pos >= s.size()) {
            *error = "Wert fehlt nach dem Komma";
            return false;
        }
        if (s[pos] == '"') {
            v->strings.emplace_back();
            if (!read_quoted(s, pos, &v->strings.back(), error)) return false;
        } else if (s[pos] == '(') {
            ++pos;
            while (true) {
                int64_t n = 0;
                if (!read_number(s, pos, &n, error)) return false;
                v->numbers.push_back(n);
                if (pos < s.size() && s[pos] == ',') {
                    ++pos;
                    continue;
                }
                if (pos < s.size() && s[pos] == ')') {
                    ++pos;
                    break;
                }
                *error = "\")\" erwartet";
                return false;
            }
        } else {
            if (!v->strings.empty()) {
                *error = "Zahl nach einer Zeichenkette";
                return false;
            }
            int64_t n = 0;
            if (!read_number(s, pos, &n, error)) return false;
            v->numbers.push_back(n);
        }
    }
    return true;
}

void put8(std::vector<uint8_t>& o, int64_t v) {
    o.push_back(uint8_t(v));
}
void put16(std::vector<uint8_t>& o, int64_t v) {
    o.push_back(uint8_t(v));
    o.push_back(uint8_t(uint64_t(v) >> 8));
}
void put32(std::vector<uint8_t>& o, int64_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(uint8_t(uint64_t(v) >> (8 * i)));
}
void put_str(std::vector<uint8_t>& o, const std::string& s) {
    o.insert(o.end(), s.begin(), s.end());
    o.push_back(0);
}

bool range(int64_t v, int64_t lo, int64_t hi, std::string* error) {
    if (v < lo || v > hi) {
        *error = "Wert " + std::to_string(v) + " passt nicht in " + std::to_string(lo) + ".." + std::to_string(hi);
        return false;
    }
    return true;
}

bool want_counts(const Value& v, const std::string& prefix, std::string* error, size_t nums, size_t strs) {
    if (v.named || v.numbers.size() != nums || v.strings.size() != strs) {
        *error =
            prefix + "erwartet " + std::to_string(nums) + " Zahl(en) und " + std::to_string(strs) + " Zeichenkette(n)";
        return false;
    }
    return true;
}

constexpr int64_t kI32Low = -2147483648ll, kI32High = 4294967295ll;

bool encode_expr(const std::string& prefix, const Value& v, bool last, std::vector<uint8_t>& o, std::string* error) {
    if (v.named || v.numbers.size() != 1 || v.strings.empty() || v.strings.size() > 2) {
        *error = prefix + "erwartet Zahl,\"Name\" oder Zahl,\"Name\",\"Ausdruck\"";
        return false;
    }
    const int64_t n = v.numbers[0];
    if (!range(n, kI32Low, kI32High, error)) return false;
    const bool negative = int32_t(uint32_t(n)) < 0;
    if (v.strings.size() == 2 && !negative) {
        *error = prefix + "zweite Zeichenkette nur bei negativer Zahl";
        return false;
    }
    if (v.strings.size() == 2 && v.strings[1].empty()) {
        *error = prefix + "zweite Zeichenkette darf nicht leer sein";
        return false;
    }
    if (negative && v.strings.size() == 1 && !last) {
        *error =
            prefix + "negative Zahl ohne Ausdruck nur als letzter Operand (der Leser nähme den nächsten als Ausdruck)";
        return false;
    }
    put32(o, n);
    put_str(o, v.strings[0]);
    if (v.strings.size() == 2) put_str(o, v.strings[1]);
    return true;
}

bool encode_position(const std::string& prefix, const Value& v, std::vector<uint8_t>& o, std::string* error) {
    if (v.named) {
        if (v.named_kind != '@') {
            *error = prefix + "Positionsname mit @\"...\"";
            return false;
        }
        put32(o, int64_t(kPositionNameSentinel));
        put_str(o, v.strings[0]);
        return true;
    }
    if (!want_counts(v, prefix, error, 3, 0)) return false;
    for (int64_t x : v.numbers)
        if (!range(x, kI32Low, kI32High, error)) return false;
    if (uint32_t(v.numbers[0]) == kPositionNameSentinel) {
        *error = prefix + "erste Zahl -2 ist der Wächter für Namen";
        return false;
    }
    for (int64_t x : v.numbers) put32(o, x);
    return true;
}

bool encode_var_num(const std::string& prefix, const Value& v, std::vector<uint8_t>& o, std::string* error) {
    if (v.named) {
        if (v.named_kind != '$') {
            *error = prefix + "Variablenname mit $\"...\"";
            return false;
        }
        put32(o, int64_t(kVariableNameSentinel));
        put_str(o, v.strings[0]);
        return true;
    }
    if (!want_counts(v, prefix, error, 1, 0) || !range(v.numbers[0], kI32Low, kI32High, error)) return false;
    if (uint32_t(v.numbers[0]) == kVariableNameSentinel) {
        *error = prefix + "Zahl ist der Wächter für Variablennamen";
        return false;
    }
    put32(o, v.numbers[0]);
    return true;
}

bool encode_u8_opt_str(const std::string& prefix, const Value& v, std::vector<uint8_t>& o, std::string* error) {
    if (v.named || v.numbers.size() != 1 || !range(v.numbers[0], 0, 255, error)) {
        if (error->empty()) *error = prefix + "erwartet Zahl oder 1,\"Text\"";
        return false;
    }
    if ((v.numbers[0] == 1) != (v.strings.size() == 1) || v.strings.size() > 1) {
        *error = prefix + "Zeichenkette genau dann, wenn die Zahl 1 ist";
        return false;
    }
    put8(o, v.numbers[0]);
    if (v.numbers[0] == 1) put_str(o, v.strings[0]);
    return true;
}

bool encode_i32_or_ref(const std::string& prefix, const Value& v, std::vector<uint8_t>& o, std::string* error) {
    if (v.named) {
        if (v.named_kind != '$') {
            *error = prefix + "Variablenverweis mit $\"...\"";
            return false;
        }
        const uint8_t ref[5] = {0x9F, 0xEF, 0xBE, 0xED, 0xFE};
        o.insert(o.end(), ref, ref + 5);
        put_str(o, v.strings[0]);
        return true;
    }
    if (!want_counts(v, prefix, error, 1, 0) || !range(v.numbers[0], kI32Low, kI32High, error)) return false;
    put32(o, v.numbers[0]);
    return true;
}

// Ein Operand mit Tag tag und Wert v nach o. last: kein weiterer Operand folgt.
bool encode_operand(uint8_t tag, bool has_value, const Value& v, bool last, std::vector<uint8_t>& o,
                    std::string* error) {
    const TagKind k = tag_kind(tag);
    char head[48];
    std::snprintf(head, sizeof(head), "Tag %02X: ", tag);
    const std::string prefix = head;
    if (k == TagKind::Error) {
        *error = prefix + "kein gültiger Tag";
        return false;
    }
    if (k == TagKind::Marker) {
        if (has_value) {
            *error = prefix + "Marke ohne Wert";
            return false;
        }
        o.push_back(tag);
        return true;
    }
    if (!has_value) {
        *error = prefix + "Wert fehlt";
        return false;
    }
    o.push_back(tag);
    switch (k) {
        case TagKind::U8:
            if (!want_counts(v, prefix, error, 1, 0) || !range(v.numbers[0], 0, 255, error)) return false;
            put8(o, v.numbers[0]);
            return true;
        case TagKind::U16:
        case TagKind::U16x2:
        case TagKind::U16x4: {
            const size_t n = k == TagKind::U16 ? 1 : k == TagKind::U16x2 ? 2 : 4;
            if (!want_counts(v, prefix, error, n, 0)) return false;
            for (int64_t x : v.numbers) {
                if (!range(x, -32768, 65535, error)) return false;
                put16(o, x);
            }
            return true;
        }
        case TagKind::I32:
        case TagKind::I32x2:
        case TagKind::I32x3:
        case TagKind::I32x4: {
            const size_t n = k == TagKind::I32 ? 1 : k == TagKind::I32x2 ? 2 : k == TagKind::I32x3 ? 3 : 4;
            if (!want_counts(v, prefix, error, n, 0)) return false;
            for (int64_t x : v.numbers) {
                if (!range(x, kI32Low, kI32High, error)) return false;
                put32(o, x);
            }
            return true;
        }
        case TagKind::Str:
            if (!want_counts(v, prefix, error, 0, 1)) return false;
            put_str(o, v.strings[0]);
            return true;
        case TagKind::Str2:
            if (!want_counts(v, prefix, error, 0, 2)) return false;
            put_str(o, v.strings[0]);
            put_str(o, v.strings[1]);
            return true;
        case TagKind::I32Str:
            if (!want_counts(v, prefix, error, 1, 1) || !range(v.numbers[0], kI32Low, kI32High, error)) return false;
            put32(o, v.numbers[0]);
            put_str(o, v.strings[0]);
            return true;
        case TagKind::Expr:
            return encode_expr(prefix, v, last, o, error);
        case TagKind::Position:
            return encode_position(prefix, v, o, error);
        case TagKind::VarNum:
            return encode_var_num(prefix, v, o, error);
        case TagKind::U8OptStr:
            return encode_u8_opt_str(prefix, v, o, error);
        case TagKind::I32OrRef:
            return encode_i32_or_ref(prefix, v, o, error);
        case TagKind::Ref: {
            if (!v.named || v.named_kind != '$') {
                *error = prefix + "Variablenverweis mit $\"...\"";
                return false;
            }
            const uint8_t ref[4] = {0xEF, 0xBE, 0xED, 0xFE};
            o.insert(o.end(), ref, ref + 4);
            put_str(o, v.strings[0]);
            return true;
        }
        default:
            *error = prefix + "nicht übersetzbar";
            return false;
    }
}

bool parse_kv_int(const std::string& tok, const char* key, int32_t* out) {
    const size_t n = std::strlen(key);
    if (tok.size() <= n + 1 || tok.compare(0, n, key) != 0 || tok[n] != '=') return false;
    std::string err;
    size_t pos = n + 1;
    int64_t v = 0;
    if (!read_number(tok, pos, &v, &err) || pos != tok.size()) return false;
    *out = int32_t(uint32_t(v));
    return true;
}

}  // namespace

int opcode_by_name(const std::string& name) {
    for (uint16_t op = 0; op <= kMaxOpcode; ++op)
        if (iequals(opcode_info(op).name, name)) return op;
    if (name.size() > 2 && (name[0] == 'O' || name[0] == 'o') && (name[1] == 'p' || name[1] == 'P')) {
        int64_t v = 0;
        std::string err;
        size_t pos = 2;
        if (read_number(name, pos, &v, &err) && pos == name.size() && v >= 0 && v <= 0xFFFF) return int(v);
    }
    return -1;
}

bool assemble_record(const std::string& line, std::vector<uint8_t>& out, std::string* error) {
    std::string dummy;
    if (!error) error = &dummy;
    error->clear();
    const std::vector<std::string> tok = tokens(trim(line));
    if (tok.empty()) {
        *error = "leere Zeile";
        return false;
    }
    const int op = opcode_by_name(tok[0]);
    if (op < 0) {
        *error = "unbekannter Datensatztyp " + tok[0];
        return false;
    }
    std::vector<uint8_t> body;
    if (op == kOpDialogEntry) {
        // DialogEintrag "Name" fn=<n> bild=<n>: {i32 -1; char name[64]; i32 fn; i32 bild; i32 0}
        std::string name;
        int32_t fn = 0, pic = 0;
        bool have_fn = false, have_pic = false;
        size_t pos = 0;
        if (tok.size() != 4 || !read_quoted(tok[1], pos, &name, error) || pos != tok[1].size()) {
            if (error->empty()) *error = "erwartet DialogEintrag \"Name\" fn=<n> bild=<n>";
            return false;
        }
        for (size_t i = 2; i < tok.size(); ++i) {
            if (parse_kv_int(tok[i], "fn", &fn))
                have_fn = true;
            else if (parse_kv_int(tok[i], "bild", &pic))
                have_pic = true;
        }
        if (!have_fn || !have_pic || name.size() > 64) {
            *error = "erwartet DialogEintrag \"Name\" fn=<n> bild=<n> (Name höchstens 64 Zeichen)";
            return false;
        }
        put32(body, -1);
        body.insert(body.end(), name.begin(), name.end());
        body.resize(4 + 64, 0);
        put32(body, fn);
        put32(body, pic);
        put32(body, 0);
    } else if (op == kOpBlockSelect) {
        int64_t v = 0;
        size_t pos = 0;
        if (tok.size() != 2 || !read_number(tok[1], pos, &v, error) || pos != tok[1].size() ||
            !range(v, 0, 65535, error)) {
            if (error->empty()) *error = "erwartet BlockWahl <n>";
            return false;
        }
        put16(body, v);
    } else {
        for (size_t i = 1; i < tok.size(); ++i) {
            const std::string& t = tok[i];
            if (t[0] == '!') {
                *error = "Datensatz mit Markierung " + t + " (abgeschnitten oder Fehler-Tag) ist nicht übersetzbar";
                return false;
            }
            if (t.size() < 2 || hex_value(t[0]) < 0 || hex_value(t[1]) < 0 || (t.size() > 2 && t[2] != ':')) {
                *error = "Operand \"" + t + "\": erwartet TT oder TT:wert";
                return false;
            }
            const uint8_t tag = uint8_t(hex_value(t[0]) * 16 + hex_value(t[1]));
            Value v;
            const bool has_value = t.size() > 2;
            if (has_value && !parse_value(t.substr(3), &v, error)) {
                char head[16];
                std::snprintf(head, sizeof(head), "Tag %02X: ", tag);
                *error = head + *error;
                return false;
            }
            if (!encode_operand(tag, has_value, v, i + 1 == tok.size(), body, error)) return false;
        }
    }
    if (body.size() + 4 > 0xFFFF) {
        *error = "Datensatz länger als 65.535 Byte";
        return false;
    }
    put16(out, op);
    put16(out, int64_t(body.size() + 4));
    out.insert(out.end(), body.begin(), body.end());
    return true;
}

AsmResult assemble(const std::string& text) {
    AsmResult r;
    AsmFunction* cur = nullptr;
    size_t pos = 0;
    int line_no = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        ++line_no;
        if (line_no == 1 && line.size() >= 3 && uint8_t(line[0]) == 0xEF && uint8_t(line[1]) == 0xBB &&
            uint8_t(line[2]) == 0xBF)
            line = trim(line.substr(3));
        if (line.empty() || line[0] == ';' || line.compare(0, 2, "//") == 0) continue;
        const std::string where = "Zeile " + std::to_string(line_no) + ": ";
        const bool disasm_head = line[0] == '#' && line.size() > 1 && is_digit(line[1]);
        if (line[0] == '#' && !disasm_head) continue;
        const std::vector<std::string> tok = tokens(line);
        const bool own_head = iequals(tok[0], "funktion") || iequals(tok[0], "function");
        if (disasm_head || own_head) {
            AsmFunction f;
            f.line = line_no;
            bool have_name = false;
            for (size_t i = 1; i < tok.size(); ++i) {
                const std::string& t = tok[i];
                if (t[0] == '"') {
                    size_t p = 0;
                    std::string err;
                    if (!read_quoted(t, p, &f.name, &err) || p != t.size()) {
                        r.errors.push_back(where + err);
                        f.ok = false;
                    }
                    have_name = true;
                } else if (parse_kv_int(t, "quest", &f.quest)) {
                    f.has_quest = true;
                } else if (parse_kv_int(t, "region", &f.region)) {
                    f.has_region = true;
                } else if (disasm_head && (t[0] == '@' || t[0] == '+' || t[0] == '#')) {
                    // Stelle und Länge der Disassembler-Kopfzeile gelten nicht
                } else {
                    r.errors.push_back(where + "unbekannte Angabe " + t);
                    f.ok = false;
                }
            }
            if (!have_name || f.name.empty() || f.name.size() > 64) {
                r.errors.push_back(where + "Funktionsname fehlt oder ist länger als 63 Zeichen");
                f.ok = false;
            }
            r.functions.push_back(f);
            cur = &r.functions.back();
            continue;
        }
        if (iequals(tok[0], "ende") || iequals(tok[0], "end")) {
            if (!cur) r.errors.push_back(where + "\"ende\" ohne Funktion");
            cur = nullptr;
            continue;
        }
        // Stelle aus dem Disassembler vorn abschneiden.
        std::string rec = line;
        if (is_digit(rec[0])) {
            size_t p = 0;
            while (p < rec.size() && is_digit(rec[p])) ++p;
            rec = trim(rec.substr(p));
        }
        if (rec.compare(0, 5, "Rest ") == 0) {
            r.errors.push_back(where + "Rest-Bytes des Disassemblers sind nicht übersetzbar");
            if (cur) cur->ok = false;
            continue;
        }
        if (!cur) {
            r.errors.push_back(where + "Datensatz außerhalb einer Funktion");
            continue;
        }
        std::string err;
        if (!assemble_record(rec, cur->code, &err)) {
            r.errors.push_back(where + err);
            cur->ok = false;
        }
    }
    return r;
}

}  // namespace sacred::script
