#include "assets/pe_resource.h"

#include <stdexcept>

namespace sacred {

namespace {

// Datei-Versatz einer RVA über die Abschnittstabelle.
size_t rva_to_offset(ByteView pe, size_t sections, unsigned count, uint32_t rva) {
    for (unsigned i = 0; i < count; ++i) {
        const size_t s = sections + size_t(i) * 40;
        const uint32_t va = pe.read<uint32_t>(s + 12), vsize = pe.read<uint32_t>(s + 8);
        const uint32_t raw = pe.read<uint32_t>(s + 20), rsize = pe.read<uint32_t>(s + 16);
        const uint32_t span = vsize > rsize ? vsize : rsize;
        if (rva >= va && rva - va < span) return size_t(raw) + (rva - va);
    }
    throw std::runtime_error("PE: RVA liegt in keinem Abschnitt");
}

// Eintrag mit der Nummer id (id == 0: der erste) in einem Ressourcenverzeichnis; 0, wenn es ihn nicht gibt.
uint32_t find_entry(ByteView rsrc, size_t dir, uint32_t id) {
    const unsigned named = rsrc.read<uint16_t>(dir + 12), ids = rsrc.read<uint16_t>(dir + 14);
    for (unsigned i = 0; i < named + ids; ++i) {
        const size_t e = dir + 16 + size_t(i) * 8;
        const uint32_t name = rsrc.read<uint32_t>(e);
        if (id == 0 || (!(name & 0x80000000u) && name == id)) return rsrc.read<uint32_t>(e + 4);
    }
    return 0;
}

}  // namespace

std::vector<uint8_t> pe_resource(ByteView pe, uint32_t type, uint32_t id) {
    if (pe.size < 0x40 || pe[0] != 'M' || pe[1] != 'Z') throw std::runtime_error("PE: kein MZ-Kopf");
    const uint32_t nt = pe.read<uint32_t>(0x3C);
    if (pe.read<uint32_t>(nt) != 0x00004550u) throw std::runtime_error("PE: kein PE-Kopf");
    const unsigned count = pe.read<uint16_t>(nt + 6);
    const unsigned opt_size = pe.read<uint16_t>(nt + 20);
    const size_t opt = nt + 24;
    const uint16_t magic = pe.read<uint16_t>(opt);
    const size_t dirs = opt + (magic == 0x20B ? 112 : 96);  // PE32+ hat längere Felder davor
    const uint32_t rsrc_rva = pe.read<uint32_t>(dirs + 2 * 8);
    if (!rsrc_rva) return {};
    const size_t sections = opt + opt_size;
    const size_t base = rva_to_offset(pe, sections, count, rsrc_rva);
    const ByteView rsrc = pe.from(base);

    // Typ, Nummer, Sprache: die ersten beiden müssen Verzeichnisse sein, die Sprache führt zum Blatt.
    uint32_t e = find_entry(rsrc, 0, type);
    if (!(e & 0x80000000u)) return {};
    e = find_entry(rsrc, e & 0x7FFFFFFFu, id);
    if (!(e & 0x80000000u)) return {};
    e = find_entry(rsrc, e & 0x7FFFFFFFu, 0);
    if (!e || (e & 0x80000000u)) return {};
    const uint32_t data_rva = rsrc.read<uint32_t>(e), data_size = rsrc.read<uint32_t>(e + 4);
    const ByteView d = pe.sub(rva_to_offset(pe, sections, count, data_rva), data_size);
    return std::vector<uint8_t>(d.begin(), d.end());
}

std::vector<uint8_t> pe_bitmap_file(ByteView pe, uint32_t id) {
    const std::vector<uint8_t> dib = pe_resource(pe, 2, id);  // RT_BITMAP
    if (dib.size() < 40) return {};
    const ByteView v(dib.data(), dib.size());
    const uint32_t header = v.read<uint32_t>(0);
    const uint16_t bpp = v.read<uint16_t>(14);
    uint32_t colors = v.read<uint32_t>(32);
    if (!colors && bpp <= 8) colors = 1u << bpp;
    const uint32_t pixels = 14 + header + 4 * colors;
    const uint32_t total = uint32_t(14 + dib.size());
    std::vector<uint8_t> out(14);
    out[0] = 'B';
    out[1] = 'M';
    for (int i = 0; i < 4; ++i) out[2 + i] = uint8_t(total >> (8 * i));
    for (int i = 0; i < 4; ++i) out[10 + i] = uint8_t(pixels >> (8 * i));
    out.insert(out.end(), dib.begin(), dib.end());
    return out;
}

}  // namespace sacred
