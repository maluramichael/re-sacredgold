// Regionsfunktionen des SectorRunner (script_host.h, docs/module-script.md "Regionsfunktionen").
//
// Region<n>Init (0x492880) läuft vor dem Init eines Sektors (0x4936A7), je Region einmal; die Liste steht im
// Spielstand (0x4670B9). Region<n>Enter (0x492C90) läuft, wenn ein Sektor in die 3 x 3 kommt, für die Region des
// Helden und erst wieder nach ihrem Exit. Region<n>Exit (0x493040) läuft, wenn ein Sektor die 3 x 3 verlässt und
// der Held in einer anderen Region steht als der laufenden. Keine der drei läuft als Sektorfunktion: was sie
// erzeugen, bleibt beim Verlassen des Sektors stehen (0x484FE8 markiert nur während eines Sektor-Enter).
//
// Abweichung (eigene Festlegung): das Init wird für jeden anstehenden Sektor geprüft, nicht nur für solche, deren
// eigenes Init noch aussteht. Bei neuen Ständen ist das dasselbe, ältere Stände holen ihre Regionen so nach.
// Das Original ruft Enter und Exit im selben Durchgang je Nachbarplatz abwechselnd; hier erst Enter, dann Exit.
#include <cstdio>

#include "events/events.h"
#include "game/script_host.h"
#include "game/sector_store.h"
#include "script/script_tree.h"

namespace sacred::game {

int SectorRunner::region_of_area(int area) {
    // 69 Byte bei 0x95CBFC (Leser 0x602250), ab Gebiet 0.
    static const uint8_t table[69] = {0,  1,  2,  3,  4,  7,  10,  9,  8,  111, 6,  5,  0,  25, 26, 24, 24, 24,
                                      24, 0,  15, 12, 13, 0,  110, 0,  0,  25,  0,  0,  13, 17, 16, 18, 19, 0,
                                      19, 20, 21, 23, 0,  0,  22,  22, 25, 27,  14, 28, 20, 26, 51, 52, 53, 54,
                                      55, 56, 57, 58, 59, 60, 61,  62, 63, 64,  65, 66, 67, 68, 69};
    return area >= 0 && area < 69 ? table[area] : -1;
}

int SectorRunner::region_at(int sx, int sy) const {
    const SectorKey* key = store_.archive().find(sx, sy);
    return key ? region_of_area(key->area) : -1;
}

int SectorRunner::run_region(int region, const char* what, Origin origin) {
    char name[32];
    std::snprintf(name, sizeof(name), "Region%d%s", region, what);
    // Steht ein Name mehrfach im Baum, merkt sich die Exe den ersten und den letzten (0x46A68F) und führt erst den
    // letzten, dann den ersten aus (0x492BFB); ein mittlerer läuft nie.
    const std::vector<script::FunctionBlock>& f = tree_.vectoren().functions;
    int first = 0, last = 0;
    for (size_t i = 1; i < f.size(); ++i) {
        if (!script::iequals(f[i].name, name)) continue;
        if (!first) first = int(i);
        last = int(i);
    }
    int ran = 0;
    host_.begin(origin);
    if (last != first) it_.run_function(last), ++ran;
    if (first) it_.run_function(first), ++ran;
    host_.begin(Origin::Script);
    return ran;
}

void SectorRunner::region_init(int sx, int sy) {
    const int region = region_at(sx, sy);
    // Auch eine Region ohne Funktion wird eingetragen (die Suche gibt -1, 0x492BF3 springt nur bei 0).
    if (region < 0 || !regions_.emplace(region, false).second) return;
    const size_t before = pop_.creatures().size();
    stats_.region_inits += uint64_t(run_region(region, "Init", Origin::Init));
    // Ohne Sektor erzeugt: der Standort gilt als Herkunft (Spielstände des Originals, original_creatures.cpp).
    for (size_t i = before; i < pop_.creatures().size(); ++i) {
        Creature& c = pop_.creatures()[i];
        if (c.origin != Origin::Init || c.origin_sx >= 0) continue;
        c.origin_sx = c.sector_x();
        c.origin_sy = c.sector_y();
    }
}

void SectorRunner::region_enter() {
    const int region = region_at(cx_, cy_);
    // Das Original führt die Inits aller neun Sektoren vor dem ersten Enter aus: das des Helden zuerst.
    region_init(cx_, cy_);
    const auto at = regions_.find(region);
    if (at == regions_.end() || at->second) return;
    stats_.region_enters += uint64_t(run_region(region, "Enter", Origin::Script));
    // 0x492F51: gibt es noch keine laufende Region, wird es die erste schon betretene (nicht diese).
    for (auto it = regions_.begin(); region_ < 0 && it != regions_.end(); ++it)
        if (it->second) region_ = it->first;
    regions_[region] = true;
    if (events_) events_->emit(events::RegionEntered{region});
}

void SectorRunner::region_exit() {
    const int hero = region_at(cx_, cy_);
    if (region_ == hero) return;
    const auto at = regions_.find(region_);
    if (at == regions_.end()) return;
    stats_.region_exits += uint64_t(run_region(region_, "Exit", Origin::Script));
    regions_[region_] = false;
    region_ = hero;
}

}  // namespace sacred::game
