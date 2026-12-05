#pragma once
// Nachladen im Hintergrund: ein eigener Faden lädt Sektoren (Entpacken, Ketten lesen, Lagen) und entpackt
// Texturen aus texture.pak, jeweils mit eigenen Dateien (RandomAccessFile ist nicht threadsicher). Der
// Hauptfaden holt die Ergebnisse ab, legt Sektoren in den SectorStore und lädt Texturen hoch (Grafik nur im
// Hauptfaden). Sektoren gehen vor Texturen.
//
// XP: CreateThread, CRITICAL_SECTION und ein Ereignis (keine SRW-Sperren, kein std::thread, siehe
// engine/audio/lock.h). Windows-Header nur in streamer.cpp.
#include <cstdint>
#include <memory>
#include <string>

#include "core/image.h"
#include "game/sector_store.h"

namespace sacred {
class Vfs;
}

namespace sacred::scene {

class Streamer {
public:
    // Öffnet die Archive im Faden selbst (texture.pak liest beim Öffnen alle Köpfe).
    explicit Streamer(const Vfs& vfs);
    ~Streamer();
    Streamer(const Streamer&) = delete;
    Streamer& operator=(const Streamer&) = delete;

    // Aufträge; doppelte werden zusammengefasst. Texturaufträge über max_textures warten verworfen.
    void request_sector(int sx, int sy);
    void request_texture(uint32_t index);
    // Offene Texturaufträge verwerfen (Kamera springt).
    void drop_texture_requests();

    struct SectorResult {
        int x = 0, y = 0;
        std::shared_ptr<game::SectorData> data;
    };
    struct TextureResult {
        uint32_t index = 0;
        Image image;  // leer: Eintrag leer oder Fehler
    };
    bool pop_sector(SectorResult& out);
    bool pop_texture(TextureResult& out);

    size_t pending_sectors() const;
    size_t pending_textures() const;
    bool ready() const;  // Archive im Faden geöffnet
    uint64_t sectors_loaded() const;
    uint64_t textures_decoded() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sacred::scene
