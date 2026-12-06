#pragma once
// Mehrere Texturarchive, fortlaufend nummeriert: erst alle Einträge von texture.pak, dahinter die der
// Zusatzarchive in der Reihenfolge von add. Auf diese Nummern verweist Items.pak +0x08; die Überlagerungen
// (Items0n.pak) erhöhen sie dafür um die Texturzahl der davor geladenen Archive (gamedata/items.h,
// OpenSacred docs/02 §6.1 nach Sacred.exe 0x429190). In GOG 2.28 gibt es texture.pak und texture03.pak, die
// Nummern dort beginnen hinter texture.pak.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/texture.h"

namespace sacred {

class TextureSet {
public:
    void add(const TextureArchive* archive) { archives_.push_back(archive); }
    size_t archives() const { return archives_.size(); }
    const TextureArchive& archive(size_t a) const { return *archives_[a]; }

    uint32_t count() const {
        uint32_t n = 0;
        for (const TextureArchive* a : archives_) n += a->count();
        return n;
    }
    // Fortlaufende Nummer des Eintrags local im Archiv a.
    uint32_t index_of(size_t a, uint32_t local) const {
        uint32_t base = 0;
        for (size_t i = 0; i < a && i < archives_.size(); ++i) base += archives_[i]->count();
        return base + local;
    }
    // Archiv und Eintrag zur fortlaufenden Nummer; false außerhalb.
    bool resolve(uint32_t index, const TextureArchive** archive, uint32_t* local) const {
        for (const TextureArchive* a : archives_) {
            if (index < a->count()) {
                *archive = a;
                *local = index;
                return true;
            }
            index -= a->count();
        }
        return false;
    }

private:
    std::vector<const TextureArchive*> archives_;
};

}  // namespace sacred
