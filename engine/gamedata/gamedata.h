#pragma once
// Alle Spieldaten-Tabellen auf einmal über das Dateisystem mit Mod-Überlagerung (assets/vfs.h).
// Reihenfolge wie im Client, soweit bekannt (OpenSacred docs/02-data-formats.md §6.1, §6.2;
// openheilig formats/pak-containers.md "Generated weapon definitions"):
//   Items.pak, dann die Überlagerungen PAK/Items00.pak bis Items15.pak (in 2.28 nur Items03.pak), dann
//   Weapon.pak und der Vererbungsdurchlauf (items.h). Die rund hundert Einzelkorrekturen, die der Client
//   beim Laden von Hand an Items-Sätzen vornimmt (OpenSacred §6.1 "The client's changes"), sind nicht
//   nachgebaut (offen, docs/module-gamedata.md).
#include <string>
#include <vector>

#include "gamedata/bin_tables.h"
#include "gamedata/creatures.h"
#include "gamedata/hero_template.h"
#include "gamedata/items.h"
#include "gamedata/motions.h"
#include "gamedata/sound_profiles.h"
#include "gamedata/text.h"
#include "gamedata/triggers.h"
#include "gamedata/weapons.h"

namespace sacred {

class Vfs;

struct GameData {
    TextTable texts;
    ItemTable items;
    size_t item_overlays = 0;         // übernommene Überlagerungssätze
    InheritanceStats inheritance;
    CreatureTable creatures;
    WeaponTable weapons;
    MotionTable motions;
    SoundProfileTable sound_profiles;
    TriggerTable triggers;
    BalanceTable balance;
    WorldBin world;
    World2Bin world2;
    SetsBin sets;
    WpmodBin wpmod;
    WeaBin wea;
    TreppeBin treppe;
    StaticRemapBin static_remap;
    PointsBin merc, merc_addon, multi_start;
    RustBin rust;
    std::vector<HeroTemplate> heroes;  // Templates/Hero00.ptx .. Hero07.ptx in Dateireihenfolge

    // language: Verzeichnis unter scripts/ ("us" in der GOG-Fassung).
    static GameData load(const Vfs& vfs, const std::string& language = "us");

    // Namen im Spiel (leer, wenn global.res keinen Text hat). Belegte Verknüpfungen:
    // Kreatur und Weapon.pak-Satz über die Dezimalschreibweise ihrer Kennung (OpenSacred §6.2, §8).
    std::string creature_name(uint32_t id) const { return texts.text_by_number(id); }
    std::string weapon_name(uint32_t id) const { return texts.text_by_number(id); }
    std::string set_name(const ItemSet& s) const { return texts.text(s.text_id()); }
};

// Zählung der Texturen in einem Texturarchiv (u32 @4 im PAK-Kopf), 0 wenn die Datei fehlt.
uint32_t texture_archive_count(const Vfs& vfs, const std::string& rel);

// Verschiebung der Texturnummern für PAK/Items<n>.pak: Summe der Zählungen von texture.pak und
// texture00.pak .. texture<n-1>.pak (fehlende zählen 0). Für Items03.pak belegt (OpenSacred §6.1: 25.535,
// also die Zählung von texture.pak), für andere n vermutet.
uint32_t item_overlay_texture_offset(const Vfs& vfs, int n);

}  // namespace sacred
