#pragma once
// Texturen der Welt im Renderer: Einträge aus texture.pak werden einmal hochgeladen und bleiben, bis der Platz
// für neuere gebraucht wird. Bilder mit 256 x 256 Texeln (alle Kachelblätter, alle MIX-Atlanten, belegt in
// docs/module-world.md) liegen in Seitentexturen zu 8 x 8 Plätzen (2048 x 2048, kleiner, wenn die Karte weniger
// kann), damit aufeinanderfolgende Zeichenaufrufe dieselbe Textur behalten und der Renderer sie zusammenfasst.
// Getrennte Seiten für ARGB4444 (Format 4 in texture.pak, verlustfrei als D3DFMT_A4R4G4B4, halber Speicher)
// und A8R8G8B8 (Format 6). Andere Größen bekommen eine eigene Textur.
//
// Speicher (32-Bit-Prozess): Obergrenze in Plätzen für die Seiten und in Byte für die einzelnen Texturen; der am
// längsten unbenutzte Platz wird ersetzt, nie einer, der im laufenden Bild schon benutzt wurde.
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "assets/texture_set.h"
#include "core/image.h"
#include "gfx/renderer.h"

namespace sacred::scene {

// Wo ein Eintrag im Renderer liegt: Textur und Abbildung der normierten Koordinaten des Bilds (u, v in 0..1)
// auf die Textur: u' = u0 + u * su.
struct TexRef {
    TextureId id = 0;
    float u0 = 0, v0 = 0, su = 1, sv = 1;
    int width = 0, height = 0;  // Bildgröße in Texeln
    float map_u(float u) const { return u0 + u * su; }
    float map_v(float v) const { return v0 + v * sv; }
};

struct TexturePageStats {
    uint64_t uploads = 0, sync_decodes = 0, evictions = 0, failures = 0, page_textures = 0;
    size_t resident = 0, standalone_bytes = 0;
};

class TexturePages {
public:
    // slots: Plätze zu 256 x 256 insgesamt (beide Formate), standalone_budget: Byte für Einzeltexturen.
    TexturePages(Renderer& r, const TextureArchive& archive, int slots = 1024, size_t standalone_budget = 64u << 20);
    ~TexturePages();
    TexturePages(const TexturePages&) = delete;
    TexturePages& operator=(const TexturePages&) = delete;

    // Zusatzarchiv: seine Einträge folgen in der Nummerierung (assets/texture_set.h).
    void add_archive(const TextureArchive& archive) { set_.add(&archive); }

    // Seiten im Voraus anlegen: eine neue Seite mitten im Spiel kostet 10 bis 20 ms (Speicher und Hochladen).
    void reserve(int pages_4444, int pages_8888);
    // Neues Bild: Plätze, die in diesem Bild benutzt werden, sind geschützt.
    void begin_frame() { ++frame_; }

    // Eintrag, wenn er schon hochgeladen ist (markiert ihn als benutzt), sonst nullptr.
    const TexRef* find(uint32_t index);
    bool resident(uint32_t index) const { return entries_.count(index) != 0; }
    // Eintrag; fehlt er, wird er sofort entpackt und hochgeladen (zählt als sync_decode). nullptr bei leerem
    // oder fehlerhaftem Eintrag oder wenn kein Platz frei wird.
    const TexRef* get(uint32_t index, bool allow_page = true);
    // Fertig entpacktes Bild ablegen (aus dem Hintergrundfaden).
    const TexRef* upload(uint32_t index, const Image& img, bool allow_page = true);
    // Bewegtes Bild außerhalb der Archive (Zusatzschichten, model/item_effect.h): je key eine eigene Textur, deren
    // Inhalt jeder Aufruf durch img ersetzt. 0, wenn der Renderer sie nicht anlegen kann.
    TextureId animated(uint32_t key, const Image& img);
    // The texture animated() made for this key, 0 without one.
    TextureId animated(uint32_t key) const {
        const auto it = animated_.find(key);
        return it == animated_.end() ? 0 : it->second;
    }
    // Eintrag gilt als nicht ladbar (leer, Fehler): nicht noch einmal versuchen.
    bool failed(uint32_t index) const { return failed_.count(index) != 0; }

    const TexturePageStats& stats() const { return stats_; }
    int page_size() const { return page_size_; }

private:
    struct Slot {
        int page = -1;  // Index in pages_
        int x = 0, y = 0;
        uint32_t index = 0;
        bool used = false;
        uint64_t last = 0;
    };
    struct Page {
        TextureId id = 0;
        bool argb4444 = true;
    };
    struct Entry {
        TexRef ref;
        int slot = -1;     // Seitenplatz, -1: Einzeltextur
        size_t bytes = 0;  // Einzeltextur
        uint64_t last = 0;
    };

    int take_slot(bool argb4444);
    int add_page(bool argb4444);
    void evict_standalone(size_t need);

    Renderer& r_;
    TextureSet set_;
    int page_size_ = 2048, per_row_ = 8, max_slots_ = 1024;
    size_t standalone_budget_ = 0, standalone_bytes_ = 0;
    std::vector<Page> pages_;
    std::vector<Slot> slots_;
    std::map<uint32_t, Entry> entries_;
    std::map<uint32_t, bool> failed_;
    std::map<uint32_t, TextureId> animated_;
    uint64_t frame_ = 1;
    TexturePageStats stats_;
};

}  // namespace sacred::scene
