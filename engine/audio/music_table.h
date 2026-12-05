#pragma once
// Musik-Kennungen: Tonprofile (sound_profiles.h) und Skripte nennen Musik mit derselben Kennung wie Töne
// aus sound.pak. Die Kennungen 6500 bis 6717 liegen nicht in sound.pak, sondern als Datei mp3/<Name>.mp3.
//
// Herkunft: die Namenstabelle der GOG-Exe 2.28 bei VA 0x964870 (Dateistelle 0x564870, 6.869 Einträge
// {u32 Kennung; char Name[64]}, beschrieben in OpenSacred docs/02-data-formats.md §10.2). Für dieses Paket
// am 05.12.2026 gelesen und mit den 173 Dateien unter mp3/ abgeglichen (belegt): 171 Dateien haben eine
// Kennung SOUND_FX_<Dateiname>, alle im Bereich 6500 bis 6717; ATMOSPOT_WATERFALL.mp3 und
// ATMO_VILLAGE_SIEGE_MILITARY.mp3 haben keine. Die 88 Musik-Kennungen der Profile "music",
// "jingle_extension" und "atmospot_waterfall" stehen alle in der Tabelle. Übernommen sind nur Kennung und
// Dateiname der 171 Musikstücke (Daten, kein Code); die Schreibweise ist die der Dateien.
//
// Achtung: Profil 10 "atmospot_waterfall" nennt Kennung 6507, das ist ATMO_VILLAGE_SIEGE_MILITARY_SUMMER,
// nicht die Datei ATMOSPOT_WATERFALL.mp3 (belegt, deckt sich mit openheilig install-inventory.md "Audio").
#include <cstdint>
#include <string>

namespace sacred {

constexpr uint32_t kFirstMusicId = 6500;
constexpr uint32_t kLastMusicId = 6717;

// Dateiname ohne Endung ("MUSIC_WOOD01"), nullptr wenn die Kennung keine Musik ist.
const char* music_name(uint32_t id);
// Relativer Pfad für das Vfs ("mp3/MUSIC_WOOD01.mp3"), leer wenn die Kennung keine Musik ist.
std::string music_path(uint32_t id);
// Kennung zu einem Dateinamen (mit oder ohne ".mp3", Groß/klein egal), 0 wenn unbekannt.
uint32_t music_id(const std::string& name);
// Zahl der Einträge (171).
size_t music_table_size();

}  // namespace sacred
