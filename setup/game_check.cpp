#include "game_check.h"

#include <windows.h>
#include <wincrypt.h>

// SDK 7.1A blendet CALG_SHA_256 bei _WIN32_WINNT=0x0501 aus (gilt dort erst ab XP SP3). Der Anbieter PROV_RSA_AES
// kann SHA256 ab XP SP3, der Mindestversion des Projekts. ALG_SID_SHA_256 = 12 laut wincrypt.h.
#ifndef CALG_SHA_256
#define CALG_SHA_256 (ALG_CLASS_HASH | ALG_TYPE_ANY | 12)
#endif

namespace sacred::setup {
namespace {

// Bekannte Fassungen. Belegt an der GOG-Fassung 2.28 (Build 17769, Installer setup_sacred_gold_2.28_(17769).exe,
// mit innoextract --language english entpackt), Hashes gemessen am 05.12.2026 mit sha256sum. Sacred.exe hat
// md5 b35c68aa71b2df1f99ba7e8232fb1013 wie in docs/exe.md. Englisch und Deutsch liefern dieselben Dateien.
// Weitere Fassungen (Steam, CD) kommen hinzu, sobald ein Tester seine Hashes aus dem Setup-Fenster schickt.
struct KnownVersion {
    const wchar_t* name;
    const char* exe_sha256;
    const char* text_sha256;
};
const KnownVersion kKnown[] = {
    {L"GOG 2.28", "db9b86a44c8c1cc8c5ed9e3f427121ab8b4ed62760861e58995f10af9d971e74",
     "6f8ea02d0e73a73c24739ab634b76d29ba77d628fdec4fb1e29ccbc50c619c5a"},
};

// Was die Engine mindestens braucht. Sacred.exe selbst nicht (nur für den Hash und das Icon).
const wchar_t* const kRequired[] = {L"PAK\\texture.pak", L"World\\sectors.wldx", L"scripts\\us\\global.res"};

bool is_file(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring join(std::wstring dir, const wchar_t* rel) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + rel;
}

}  // namespace

std::string sha256_file(const std::wstring& path) {
    std::string hex;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return hex;
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    bool ok = CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
              CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash);
    static BYTE buf[1 << 16];
    DWORD got = 0;
    while (ok && ReadFile(f, buf, sizeof(buf), &got, nullptr) && got > 0) ok = CryptHashData(hash, buf, got, 0) != 0;
    BYTE digest[32];
    DWORD len = sizeof(digest);
    if (ok && CryptGetHashParam(hash, HP_HASHVAL, digest, &len, 0) && len == sizeof(digest)) {
        static const char kHex[] = "0123456789abcdef";
        for (BYTE b : digest) hex += kHex[b >> 4], hex += kHex[b & 15];
    }
    if (hash) CryptDestroyHash(hash);
    if (prov) CryptReleaseContext(prov, 0);
    CloseHandle(f);
    return hex;
}

GameCheck check_game_dir(const std::wstring& dir) {
    GameCheck c;
    if (dir.empty()) return c;
    for (const wchar_t* rel : kRequired) {
        if (!is_file(join(dir, rel))) {
            c.missing = rel;
            return c;
        }
    }
    c.exe_sha256 = sha256_file(join(dir, L"Sacred.exe"));
    c.text_sha256 = sha256_file(join(dir, kRequired[2]));
    c.state = GameState::Unknown;
    for (const KnownVersion& k : kKnown) {
        if (c.exe_sha256 == k.exe_sha256 && c.text_sha256 == k.text_sha256) {
            c.state = GameState::Known;
            c.version = k.name;
        }
    }
    return c;
}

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

}  // namespace sacred::setup
