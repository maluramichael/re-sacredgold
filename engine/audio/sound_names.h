#pragma once
// Tonnamen der Skripte (PlaySound 104) zu Kennungen von sound.pak. Die Spieldaten selbst führen keine Namen: die
// Tabelle {u32 Kennung; char Name[64]} (6.869 Einträge ab "SOUND_FX_INVALID") steht in der GOG-Exe 2.28 bei VA
// 0x964870, wie bei music_table.h. Übernommen sind nur Kennung und Name der Töne, die PlaySound in den
// ausgelieferten 20 Skriptverzeichnissen nennt (Daten, kein Code): 1.059 verschiedene Namen, davon haben 843 (837
// ohne Rücksicht auf Groß und klein) einen Ton. Die übrigen bleiben auch im Original stumm (0x676170 findet sie
// nicht). Dazu die 66 Zeilen von RejectQuest (REJECTNQ<SERA|GLAD|MAGE|DELF|HELF|VAMP>01 bis 11, aus derselben Tabelle).
// Ein Mod kann so nur diese Namen nennen.
#include <cstddef>
#include <cstdint>
#include <string>

namespace sacred {

// Kennung in sound.pak, 0 wenn die Tabelle den Namen nicht kennt. Groß/klein egal, "SOUND_FX_" darf fehlen.
uint32_t script_sound_id(const std::string& name);
size_t script_sound_count();

}  // namespace sacred
