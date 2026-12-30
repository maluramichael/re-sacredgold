#include "gamedata/music_table.h"
#include "platform/os.h"

#include <cstring>

namespace sacred {
namespace {

struct MusicEntry {
    uint16_t id;
    const char* name;
};

// Kennung und Dateiname, aufsteigend (Herkunft in music_table.h).
const MusicEntry kMusic[] = {
    {6500, "ATMO_DESERT"},
    {6501, "ATMO_ICE"},
    {6502, "ATMO_VULCANO"},
    {6503, "ATMO_WOOD"},
    {6504, "ATMOSPOT_CEMETERY"},
    {6505, "MUSIC_DEATH"},
    {6506, "MUSIC_MENU"},
    {6507, "ATMO_VILLAGE_SIEGE_MILITARY_SUMMER"},
    {6508, "ATMOSPOT_ARENA_INDOOR"},
    {6509, "ATMOSPOT_ARENA_OUTDOOR"},
    {6510, "MUSIC_DESERT01"},
    {6511, "ATMO_DUNGEON"},
    {6512, "ATMO_DESERT_NIGHT"},
    {6513, "ATMO_ICE_NIGHT"},
    {6514, "ATMO_VULCANO_NIGHT"},
    {6515, "ATMO_WOOD_NIGHT"},
    {6516, "ATMO_DUNGEON_NIGHT"},
    {6517, "ATMO_VILLAGE_SIEGE_MILITARY_WINTER"},
    {6518, "MUSIC_PUB"},
    {6520, "MUSIC_DUNGEON01"},
    {6521, "MUSIC_DUNGEON02"},
    {6522, "MUSIC_DUNGEON03"},
    {6523, "MUSIC_DUNGEON04"},
    {6524, "Jingle_Air"},
    {6525, "Jingle_Earth"},
    {6526, "Jingle_Space"},
    {6527, "Jingle_fire"},
    {6528, "Jingle_Water"},
    {6530, "MUSIC_FIGHT01"},
    {6531, "MUSIC_FIGHT02"},
    {6532, "MUSIC_FIGHT03"},
    {6533, "MUSIC_FIGHT04"},
    {6534, "MUSIC_FIGHT05"},
    {6535, "MUSIC_FIGHT06"},
    {6536, "MUSIC_FIGHT07"},
    {6537, "MUSIC_FIGHT08"},
    {6538, "MUSIC_ARENA01"},
    {6540, "MUSIC_LAVA01"},
    {6541, "Jingle_Fanfare01"},
    {6542, "Jingle_Fanfare02"},
    {6543, "Jingle_Fanfare03"},
    {6544, "MUSIC_MASCARELL"},
    {6545, "MUSIC_BEFORE_ENDFIGHT"},
    {6546, "MUSIC_KING_IS_DEAD"},
    {6547, "MUSIC_KILLING_DEMORDEY"},
    {6548, "MUSIC_ENTER_KHORADNUR"},
    {6549, "MUSIC_FIGHT_GIANTSPIDER"},
    {6550, "MUSIC_VILLAGE01"},
    {6551, "MUSIC_VILLAGE_SIEGE_MILITARY"},
    {6552, "MUSIC_VILLAGE_SIEGE_UNDEAD"},
    {6553, "MeetDeMordrey"},
    {6554, "MeetShaddar"},
    {6555, "MeetShareefa"},
    {6556, "MeetValor"},
    {6557, "MeetVilya"},
    {6558, "MUSIC_DEMON_ENDFIGHT"},
    {6560, "MUSIC_WOOD01"},
    {6561, "MUSIC_WOOD02"},
    {6562, "MUSIC_WOOD03"},
    {6563, "MUSIC_ICE01"},
    {6564, "MUSIC_FIGHT09"},
    {6565, "MUSIC_FIGHT10"},
    {6569, "MUSIC_WRONGLEVEL"},
    {6570, "JINGLE_FIGHT_OVER01"},
    {6571, "JINGLE_FIGHT_OVER02"},
    {6572, "JINGLE_FIGHT_OVER03"},
    {6573, "JINGLE_FIGHT_OVER04"},
    {6574, "JINGLE_FIGHT_OVER05"},
    {6575, "JINGLE_FIGHT_OVER06"},
    {6576, "JINGLE_FIGHT_OVER07"},
    {6577, "JINGLE_FIGHT_OVER08"},
    {6578, "JINGLE_FIGHT_OVER09"},
    {6579, "JINGLE_FIGHT_OVER10"},
    {6580, "JINGLE_FIGHT_OVER11"},
    {6581, "JINGLE_FIGHT_OVER12"},
    {6582, "JINGLE_FIGHT_OVER13"},
    {6583, "JINGLE_FIGHT_OVER14"},
    {6584, "JINGLE_FIGHT_OVER15"},
    {6585, "JINGLE_FIGHT_OVER16"},
    {6602, "JINGLE_DANGER01"},
    {6603, "JINGLE_DANGER02"},
    {6604, "JINGLE_DANGER03"},
    {6605, "JINGLE_DANGER04"},
    {6606, "JINGLE_DANGER05"},
    {6607, "JINGLE_DANGER06"},
    {6608, "JINGLE_DANGER07"},
    {6609, "JINGLE_DANGER08"},
    {6610, "JINGLE_DANGER09"},
    {6611, "JINGLE_DANGER10"},
    {6612, "JINGLE_DANGER11"},
    {6613, "JINGLE_DANGER12"},
    {6614, "JINGLE_DANGER13"},
    {6615, "JINGLE_DANGER14"},
    {6616, "JINGLE_DANGER15"},
    {6617, "JINGLE_DANGER16"},
    {6618, "JINGLE_FIGHT_EASY01"},
    {6619, "JINGLE_FIGHT_EASY02"},
    {6620, "JINGLE_FIGHT_EASY03"},
    {6621, "JINGLE_FIGHT_EASY04"},
    {6622, "JINGLE_FIGHT_EASY05"},
    {6623, "JINGLE_FIGHT_EASY06"},
    {6624, "JINGLE_FIGHT_EASY07"},
    {6625, "JINGLE_FIGHT_EASY08"},
    {6626, "JINGLE_FIGHT_EASY09"},
    {6627, "JINGLE_FIGHT_EASY10"},
    {6628, "JINGLE_FIGHT_EASY11"},
    {6629, "JINGLE_FIGHT_EASY12"},
    {6630, "JINGLE_FIGHT_EASY13"},
    {6631, "JINGLE_FIGHT_EASY14"},
    {6632, "JINGLE_FIGHT_EASY15"},
    {6633, "JINGLE_FIGHT_EASY16"},
    {6634, "JINGLE_FIGHT_NORMAL01"},
    {6635, "JINGLE_FIGHT_NORMAL02"},
    {6636, "JINGLE_FIGHT_NORMAL03"},
    {6637, "JINGLE_FIGHT_NORMAL04"},
    {6638, "JINGLE_FIGHT_NORMAL05"},
    {6639, "JINGLE_FIGHT_NORMAL06"},
    {6640, "JINGLE_FIGHT_NORMAL07"},
    {6641, "JINGLE_FIGHT_NORMAL08"},
    {6642, "JINGLE_FIGHT_NORMAL09"},
    {6643, "JINGLE_FIGHT_NORMAL10"},
    {6644, "JINGLE_FIGHT_NORMAL11"},
    {6645, "JINGLE_FIGHT_NORMAL12"},
    {6646, "JINGLE_FIGHT_NORMAL13"},
    {6647, "JINGLE_FIGHT_NORMAL14"},
    {6648, "JINGLE_FIGHT_NORMAL15"},
    {6649, "JINGLE_FIGHT_NORMAL16"},
    {6650, "JINGLE_FIGHT_HARD01"},
    {6651, "JINGLE_FIGHT_HARD02"},
    {6652, "JINGLE_FIGHT_HARD03"},
    {6653, "JINGLE_FIGHT_HARD04"},
    {6654, "JINGLE_FIGHT_HARD05"},
    {6655, "JINGLE_FIGHT_HARD06"},
    {6656, "JINGLE_FIGHT_HARD07"},
    {6657, "JINGLE_FIGHT_HARD08"},
    {6658, "JINGLE_FIGHT_HARD09"},
    {6659, "JINGLE_FIGHT_HARD10"},
    {6660, "JINGLE_FIGHT_HARD11"},
    {6661, "JINGLE_FIGHT_HARD12"},
    {6662, "JINGLE_FIGHT_HARD13"},
    {6663, "JINGLE_FIGHT_HARD14"},
    {6664, "JINGLE_FIGHT_HARD15"},
    {6665, "JINGLE_FIGHT_HARD16"},
    {6666, "JINGLE_MAINQUEST_DONE01"},
    {6667, "JINGLE_MAINQUEST_DONE02"},
    {6668, "JINGLE_MAINQUEST_DONE03"},
    {6669, "JINGLE_MAINQUEST_DONE04"},
    {6670, "JINGLE_MAINQUEST_DONE05"},
    {6671, "JINGLE_MAINQUEST_DONE06"},
    {6672, "JINGLE_MAINQUEST_DONE07"},
    {6673, "JINGLE_MAINQUEST_DONE08"},
    {6674, "JINGLE_MAINQUEST_DONE09"},
    {6675, "JINGLE_MAINQUEST_DONE10"},
    {6700, "MENU_ADDON"},
    {6701, "MUSIC_PILZWALD"},
    {6702, "MUSIC_HAUPTSTADT"},
    {6703, "MUSIC_NUKNUK"},
    {6704, "MUSIC_KARIBIK"},
    {6705, "MUSIC_DRYADEN"},
    {6706, "MUSIC_WAYTOHELL"},
    {6707, "MUSIC_HELL"},
    {6708, "MUSIC_FIGHT_KARIBIK"},
    {6709, "MUSIC_FIGHT_NUKNUK"},
    {6710, "MUSIC_DUNGEON_PIRATEN"},
    {6711, "ATMO_KARIBIK"},
    {6712, "ATMO_PILZWALD"},
    {6713, "ATMO_HELL"},
    {6714, "MUSIC_DUNGEON_NUKNUK"},
    {6715, "MUSIC_PIRATENPUB"},
    {6716, "MUSIC_DUNGEON_KARIBIK"},
    {6717, "MUSIC_KARIBIK_NETT"},
};

}  // namespace

const char* music_name(uint32_t id) {
    if (id < kFirstMusicId || id > kLastMusicId) return nullptr;
    for (const MusicEntry& e : kMusic)
        if (e.id == id) return e.name;
    return nullptr;
}

std::string music_path(uint32_t id) {
    const char* n = music_name(id);
    return n ? std::string("mp3/") + n + ".mp3" : std::string();
}

uint32_t music_id(const std::string& name) {
    std::string n = name;
    if (n.size() > 4 && _stricmp(n.c_str() + n.size() - 4, ".mp3") == 0) n.resize(n.size() - 4);
    for (const MusicEntry& e : kMusic)
        if (_stricmp(e.name, n.c_str()) == 0) return e.id;
    return 0;
}

size_t music_table_size() {
    return sizeof(kMusic) / sizeof(kMusic[0]);
}

}  // namespace sacred
