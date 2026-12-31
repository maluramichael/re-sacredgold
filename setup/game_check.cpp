#include "game_check.h"

#include <algorithm>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>

#include <re/ci_path.h>
#endif

#include "sha256.h"

namespace sacred::setup {
namespace {

// Bekannte Fassungen. Belegt an der GOG-Fassung 2.28 (Build 17769, Installer setup_sacred_gold_2.28_(17769).exe,
// mit innoextract --language english entpackt), Hashes gemessen am 05.12.2026 mit sha256sum. Sacred.exe hat
// md5 b35c68aa71b2df1f99ba7e8232fb1013 wie in docs/exe.md. Englisch und Deutsch liefern dieselben Dateien.
// Weitere Fassungen (Steam, CD) kommen hinzu, sobald ein Tester seine Hashes aus dem Setup-Fenster schickt.
struct KnownVersion {
    const char* name;
    const char* exe_sha256;
    const char* text_sha256;
};
const KnownVersion kKnown[] = {
    {"GOG 2.28", "db9b86a44c8c1cc8c5ed9e3f427121ab8b4ed62760861e58995f10af9d971e74",
     "6f8ea02d0e73a73c24739ab634b76d29ba77d628fdec4fb1e29ccbc50c619c5a"},
};

// Was die Engine mindestens braucht. Sacred.exe selbst nicht (nur für den Hash und das Icon).
const char* const kRequired[] = {"PAK\\texture.pak", "World\\sectors.wldx"};
// The texts lie under scripts/us (GOG) or scripts/de (German retail), GameData::load reads either.
const char* const kTexts[] = {"scripts\\us\\global.res", "scripts\\de\\global.res"};

#ifdef _WIN32
bool is_file(const FsString& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

FsString join(FsString dir, const char* rel) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + to_fs(rel);
}

FsString shown(const char* rel) {
    return to_fs(rel);
}
#else
bool is_file(const FsString& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// The data spell their names in any case, Linux does not forgive that.
FsString join(const FsString& dir, const char* rel) {
    return re::ci_path(dir + "/" + rel);
}

FsString shown(const char* rel) {
    std::string out = rel;
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
}
#endif

}  // namespace

#ifdef _WIN32
FsString to_fs(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), &out[0], n);
    return out;
}

std::string from_fs(const FsString& text) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &out[0], n, nullptr, nullptr);
    return out;
}
#else
FsString to_fs(const std::string& utf8) {
    return utf8;
}

std::string from_fs(const FsString& text) {
    return text;
}
#endif

std::string sha256_file(const FsString& path) {
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file) return std::string();
    Sha256 hash;
    std::vector<char> part(1 << 16);
    while (file) {
        file.read(part.data(), std::streamsize(part.size()));
        hash.update(reinterpret_cast<const uint8_t*>(part.data()), size_t(file.gcount()));
    }
    return file.bad() ? std::string() : hash.finish();
}

GameCheck check_game_dir(const FsString& dir) {
    GameCheck c;
    if (dir.empty()) return c;
    for (const char* rel : kRequired) {
        if (!is_file(join(dir, rel))) {
            c.missing = shown(rel);
            return c;
        }
    }
    const char* text = is_file(join(dir, kTexts[0])) ? kTexts[0] : kTexts[1];
    if (!is_file(join(dir, text))) {
        c.missing = shown(kTexts[0]);
        return c;
    }
    c.exe_sha256 = sha256_file(join(dir, "Sacred.exe"));
    c.text_sha256 = sha256_file(join(dir, text));
    c.state = GameState::Unknown;
    for (const KnownVersion& k : kKnown) {
        if (c.exe_sha256 == k.exe_sha256 && c.text_sha256 == k.text_sha256) {
            c.state = GameState::Known;
            c.version = to_fs(k.name);
        }
    }
    return c;
}

std::string edition_text(const GameCheck& check) {
    if (check.state == GameState::Known) return from_fs(check.version);
    if (check.state == GameState::Missing) return "none, " + from_fs(check.missing) + " is missing";
    const std::string exe = check.exe_sha256.empty() ? "missing" : check.exe_sha256;
    return "unknown (Sacred.exe " + exe + ", global.res " + check.text_sha256 + ")";
}

#ifdef _WIN32
std::wstring find_gog_dir() {
    // 32-Bit-Prozess: HKLM\SOFTWARE landet unter 64-Bit-Windows in WOW6432Node, wo GOG schreibt (bei re-silver auf dem
    // Entwicklungsrechner belegt, Wert "path" = Installationsordner). Die Spiel-Kennung 1207658688 steht in
    // goggame-1207658688.info der Sacred-Gold-Installation.
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games\\1207658688", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return L"";
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, L"path", nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || type != REG_SZ) return L"";
    return buf;
}
#endif

}  // namespace sacred::setup
