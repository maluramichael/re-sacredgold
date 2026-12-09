#include "game/achievement_account.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <utility>

#include "core/file.h"

namespace sacred::game {
namespace {

constexpr int kVersion = 1;
constexpr int kMaxDepth = 12;  // verschachtelter als jede Datei, die wir schreiben, gilt als kaputt

// Ein JSON-Wert, nur so viel, wie das Konto liest.
struct Json {
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    double number = 0;
    std::string str;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json* get(const char* key) const {
        for (const auto& m : members)
            if (m.first == key) return &m.second;
        return nullptr;
    }
};

class JsonReader {
public:
    explicit JsonReader(const std::string& text) : s_(text) {}
    // Ein ganzes Dokument: ein Wert, dahinter nur Leerraum.
    bool document(Json* out) {
        if (!value(out)) return false;
        ws();
        return i_ == s_.size();
    }

private:
    void ws() {
        while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    // Das erwartete Zeichen, wenn es als nächstes kommt.
    bool take(char c) {
        if (i_ >= s_.size() || s_[i_] != c) return false;
        ++i_;
        return true;
    }
    // Schließt ein Feld oder Objekt: das Zeichen dahinter, eine Ebene zurück.
    bool close() {
        ++i_;
        --depth_;
        return true;
    }
    bool literal(const char* word) {
        size_t n = 0;
        while (word[n]) ++n;
        if (s_.compare(i_, n, word) != 0) return false;
        i_ += n;
        return true;
    }
    bool value(Json* out) {
        ws();
        if (i_ >= s_.size() || depth_ > kMaxDepth) return false;
        const char c = s_[i_];
        if (c == '{') return object(out);
        if (c == '[') return array(out);
        if (c == '"') {
            out->type = Json::Type::String;
            return string(&out->str);
        }
        if (c == 't' || c == 'f') {
            out->type = Json::Type::Bool;
            out->number = c == 't' ? 1 : 0;
            return literal(c == 't' ? "true" : "false");
        }
        if (c == 'n') return literal("null");
        out->type = Json::Type::Number;
        return number(&out->number);
    }
    bool number(double* out) {
        const char* start = s_.c_str() + i_;
        char* end = nullptr;
        *out = std::strtod(start, &end);
        if (end == start) return false;
        i_ += size_t(end - start);
        return true;
    }
    bool escape(std::string* out) {
        if (i_ >= s_.size()) return false;
        const char c = s_[i_++];
        switch (c) {
            case 'n':
                *out += '\n';
                return true;
            case 't':
                *out += '\t';
                return true;
            case 'r':
                *out += '\r';
                return true;
            case 'b':
                *out += '\b';
                return true;
            case 'f':
                *out += '\f';
                return true;
            case 'u':
                return unicode(out);
            default:
                *out += c;
                return true;  // \" \\ \/
        }
    }
    // \uXXXX: bis 0xFF wird das Byte, darüber ein Fragezeichen (die Datei schreibt nie mehr).
    bool unicode(std::string* out) {
        if (i_ + 4 > s_.size()) return false;
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            const char h = s_[i_++];
            if (!std::isxdigit(static_cast<unsigned char>(h))) return false;
            v = v * 16 + unsigned(std::isdigit(static_cast<unsigned char>(h)) ? h - '0' : (std::tolower(h) - 'a' + 10));
        }
        *out += v < 0x100 ? char(v) : '?';
        return true;
    }
    bool string(std::string* out) {
        ++i_;  // "
        while (i_ < s_.size()) {
            const char c = s_[i_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (!escape(out)) return false;
            } else {
                *out += c;
            }
        }
        return false;
    }
    bool array(Json* out) {
        out->type = Json::Type::Array;
        ++i_;
        ++depth_;
        ws();
        if (i_ < s_.size() && s_[i_] == ']') return close();
        for (;;) {
            Json item;
            if (!value(&item)) return false;
            out->items.push_back(std::move(item));
            ws();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ']') return close();
            if (!take(',')) return false;
        }
    }
    bool object(Json* out) {
        out->type = Json::Type::Object;
        ++i_;
        ++depth_;
        ws();
        if (i_ < s_.size() && s_[i_] == '}') return close();
        for (;;) {
            ws();
            std::string key;
            if (i_ >= s_.size() || s_[i_] != '"' || !string(&key)) return false;
            ws();
            if (!take(':')) return false;
            Json v;
            if (!value(&v)) return false;
            out->members.emplace_back(std::move(key), std::move(v));
            ws();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == '}') return close();
            if (!take(',')) return false;
        }
    }

    const std::string& s_;
    size_t i_ = 0;
    int depth_ = 0;
};

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += ch;
        } else if (c < 0x20 || c >= 0x80) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", unsigned(c));
            out += buf;
        } else {
            out += ch;
        }
    }
    return out + "\"";
}

bool read_entry(const Json& j, AccountEntry* out) {
    if (j.type != Json::Type::Object) return false;
    const Json* id = j.get("id");
    if (!id || id->type != Json::Type::String || id->str.empty()) return false;
    out->id = id->str;
    if (const Json* hero = j.get("hero"); hero && hero->type == Json::Type::String) out->hero = hero->str;
    if (const Json* level = j.get("level"); level && level->type == Json::Type::Number) out->level = int(level->number);
    if (const Json* time = j.get("time"); time && time->type == Json::Type::Number) out->time = int64_t(time->number);
    return true;
}

}  // namespace

bool AchievementAccount::has(const std::string& id) const {
    for (const AccountEntry& e : unlocked)
        if (e.id == id) return true;
    return false;
}

bool AchievementAccount::add(const AccountEntry& e) {
    if (e.id.empty() || has(e.id)) return false;
    unlocked.push_back(e);
    return true;
}

std::string format_account(const AchievementAccount& a) {
    std::string out = "{\n  \"version\": " + std::to_string(kVersion) + ",\n  \"unlocked\": [";
    for (size_t i = 0; i < a.unlocked.size(); ++i) {
        const AccountEntry& e = a.unlocked[i];
        out += i ? ",\n    " : "\n    ";
        out += "{\"id\": " + quoted(e.id) + ", \"hero\": " + quoted(e.hero) +
               ", \"level\": " + std::to_string(e.level) + ", \"time\": " + std::to_string(e.time) + "}";
    }
    out += a.unlocked.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return out;
}

bool parse_account(const std::string& text, AchievementAccount* out) {
    out->unlocked.clear();
    Json root;
    if (!JsonReader(text).document(&root) || root.type != Json::Type::Object) return false;
    const Json* list = root.get("unlocked");
    if (!list || list->type != Json::Type::Array) return true;  // gültig, nur nichts drin
    for (const Json& item : list->items) {
        AccountEntry e;
        if (read_entry(item, &e)) out->add(e);
    }
    return true;
}

bool load_account(const std::string& path, AchievementAccount* out) {
    out->unlocked.clear();
    try {
        const std::vector<uint8_t> bytes = read_file(path);
        return parse_account(std::string(bytes.begin(), bytes.end()), out);
    } catch (const std::exception&) {
        return false;
    }
}

bool save_account(const std::string& path, const AchievementAccount& a) {
    const std::string text = format_account(a);
    return write_file_atomic(path, std::vector<uint8_t>(text.begin(), text.end()));
}

std::string account_path(const std::string& ini_path) {
    const size_t cut = ini_path.find_last_of("\\/");
    return cut == std::string::npos ? std::string("achievements.json")
                                    : path_join(ini_path.substr(0, cut), "achievements.json");
}

}  // namespace sacred::game
