#include "ui/key_names.h"

#include <cctype>
#include <cstdlib>

namespace sacred {
namespace {

struct KeyName {
    int vk;
    const char* name;
};

// Codes wie winuser.h (VK_*); die Namen sind die der Einstellungsdatei.
constexpr KeyName kKeys[] = {
    {0x08, "Backspace"},  {0x09, "Tab"},       {0x0D, "Enter"},  {0x13, "Pause"},    {0x1B, "Esc"},    {0x11, "Ctrl"},
    {0x12, "Alt"},        {0x20, "Space"},     {0x21, "PageUp"}, {0x22, "PageDown"}, {0x23, "End"},    {0x24, "Home"},
    {0x25, "Left"},       {0x26, "Up"},        {0x27, "Right"},  {0x28, "Down"},     {0x2D, "Insert"}, {0x2E, "Delete"},
    {0x70, "F1"},         {0x71, "F2"},        {0x72, "F3"},     {0x73, "F4"},       {0x74, "F5"},     {0x75, "F6"},
    {0x76, "F7"},         {0x77, "F8"},        {0x78, "F9"},     {0x79, "F10"},      {0x7A, "F11"},    {0x7B, "F12"},
    {0x91, "ScrollLock"}, {0xC0, "Backquote"},
};

bool same_name(const char* a, const std::string& b) {
    size_t i = 0;
    for (; a[i] && i < b.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return a[i] == 0 && i == b.size();
}

}  // namespace

std::string key_name(int vk) {
    if (vk == 0) return "none";
    for (const KeyName& k : kKeys)
        if (k.vk == vk) return k.name;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    return std::to_string(vk);
}

int key_code(const std::string& name) {
    if (name.empty()) return -1;
    if (same_name("none", name)) return 0;
    for (const KeyName& k : kKeys)
        if (same_name(k.name, name)) return k.vk;
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z') return name[0] - 'a' + 'A';
    if (name.size() > 3 || name.find_first_not_of("0123456789") != std::string::npos) return -1;
    const int n = std::atoi(name.c_str());
    return n >= 1 && n <= 254 ? n : -1;
}

bool loot_key_allowed(int vk) {
    if (vk == 0x11 || vk == 0x12) return true;  // Ctrl, Alt
    if (vk < 'A' || vk > 'Z') return false;
    // Spieltasten: Figur, Folgen, Pferd, Inventar, Buch, Karte
    for (const char taken : {'C', 'F', 'H', 'I', 'L', 'M'})
        if (vk == taken) return false;
    return true;
}

bool menu_key_allowed(int vk) {
    return (vk >= 0x70 && vk <= 0x76) || (vk >= 0x79 && vk <= 0x7B) || vk == 0x2D || vk == 0x2E || vk == 0x24 ||
           vk == 0x23 || vk == 0x13 || vk == 0x91 || vk == 0xC0;
}

}  // namespace sacred
