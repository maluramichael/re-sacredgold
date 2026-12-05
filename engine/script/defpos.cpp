#include "script/defpos.h"

#include <stdexcept>

namespace sacred::script {

DefPosFile parse_defpos(ByteView data) {
    DefPosFile f;
    if (data.size < 4) {
        f.rest = data.size;
        return f;
    }
    ByteReader r(data);
    const uint32_t n = r.u32();
    if (n == kDefPosCacheMagic) {
        // Laufzeitformat des Originals (u32 0x4D2, dann drei Tabellen); in 2.28 nicht ausgeliefert, nicht gelesen.
        f.client_cache = true;
        f.rest = r.remaining();
        return f;
    }
    if (uint64_t(n) * 100 > r.remaining()) throw std::runtime_error("DefPos.bin: Positionstabelle zu lang");
    f.positions.resize(n);
    for (DefPosFile::Position& p : f.positions) {
        const size_t at = r.pos();
        const uint32_t zero = r.u32();
        p.name = data.read_string(r.pos(), 64);
        r.skip(64);
        p.x = r.i32();
        p.y = r.i32();
        p.a = r.i32();
        p.b = r.i32();
        bool pad = zero == 0;
        for (size_t i = 0; i < 16; ++i)
            if (data[at + 84 + i] != 0xCC) pad = false;
        r.skip(16);
        p.padding_ok = pad;
    }
    const uint32_t m = r.u32();
    if (uint64_t(m) * 80 > r.remaining()) throw std::runtime_error("DefPos.bin: Dialogtabelle zu lang");
    f.dialog_entries.reserve(m);
    for (uint32_t i = 0; i < m; ++i) {
        f.dialog_entries.push_back(data.sub(r.pos(), 80));
        r.skip(80);
    }
    f.rest = r.remaining();
    return f;
}

}  // namespace sacred::script
