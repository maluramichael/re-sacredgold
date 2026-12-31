#include "assets/texture.h"

#include <stdexcept>

#include "core/image_file.h"
#include "core/log.h"
#include "mods/mod_set.h"
#include "re/inflate.h"

namespace sacred {

std::string to_upper_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

namespace {
constexpr size_t kEntryHeader = 0x50;
}

TextureArchive::TextureArchive(const std::string& path) : pak_(path) {
    if (pak_.magic() != "TEX") throw std::runtime_error("kein TEX-Archiv: " + path);
    infos_.resize(pak_.count());
    for (uint32_t i = 0; i < pak_.count(); ++i) {
        const PakEntry& e = pak_.entry(i);
        TextureInfo& t = infos_[i];
        if (e.offset == 0 || uint64_t(e.offset) + kEntryHeader > pak_.file_size()) continue;
        uint8_t h[kEntryHeader];
        pak_.read(e.offset, h, sizeof(h));
        ByteView v(h, sizeof(h));
        t.name = v.read_string(0, 32);
        t.width = v.read<uint16_t>(0x20);
        t.height = v.read<uint16_t>(0x22);
        t.format = v.read<uint8_t>(0x24);
        t.data_size = v.read<uint32_t>(0x25);
        const std::string key = to_upper_ascii(t.name);
        if (!key.empty() && by_name_.find(key) == by_name_.end()) by_name_[key] = i;
    }
    // Ersatzbilder aus Mods: Größe aus dem Dateikopf, Format ARGB8888.
    const std::shared_ptr<const ModSet> mods = active_mods();
    if (mods->texture_count() == 0) return;
    for (uint32_t i = 0; i < count(); ++i) {
        TextureInfo& t = infos_[i];
        if (t.name.empty()) continue;
        const ModFile* f = mods->texture(t.name);
        if (!f) continue;
        int w = 0, h = 0;
        if (!image_file_size(f->path, &w, &h) || w > 0xFFFF || h > 0xFFFF) {
            log_line("Mod-Textur %s: kein lesbares PNG/TGA, Original bleibt", f->path.c_str());
            continue;
        }
        if (w != t.width || h != t.height)
            log_line("Mod-Textur %s: %dx%d statt %ux%u wie im Original (Atlanten und Ausschnitte können verrutschen)",
                     t.name.c_str(), w, h, unsigned(t.width), unsigned(t.height));
        t.width = uint16_t(w);
        t.height = uint16_t(h);
        t.format = kTexArgb8888;
        t.data_size = uint32_t(w) * uint32_t(h) * 4;
        loose_[i] = f->path;
    }
    if (!loose_.empty()) log_line("Mods: %zu Einträge in %s durch lose Bilder ersetzt", loose_.size(), path.c_str());
}

const TextureInfo& TextureArchive::info(uint32_t i) const {
    if (i >= infos_.size()) throw std::out_of_range("Textur " + std::to_string(i) + " fehlt");
    return infos_[i];
}

Image TextureArchive::decode(uint32_t i) const {
    const TextureInfo& t = info(i);
    auto loose = loose_.find(i);
    if (loose != loose_.end()) return load_image_file(loose->second);
    const PakEntry& e = pak_.entry(i);
    const size_t texels = size_t(t.width) * size_t(t.height);
    if (t.format == kTexEmpty || texels == 0) return {};
    const uint64_t start = uint64_t(e.offset) + kEntryHeader;
    const uint64_t end = pak_.physical_end(i);
    if (end < start) throw std::runtime_error("Textur " + std::to_string(i) + ": Eintrag kürzer als der Kopf");
    // The picture is allocated only once the entry is known to hold its pixels.
    if (t.format == kTexArgb8888) {
        // Bytes B, G, R, A je Pixel: genau 0xAARRGGBB als u32 little-endian.
        if ((end - start) / 4 < texels) throw std::runtime_error("Textur " + std::to_string(i) + ": Daten zu kurz");
        Image img(t.width, t.height);
        pak_.read(start, img.pixels.data(), texels * 4);
        return img;
    }
    if (t.format != kTexArgb4444Zlib)
        throw std::runtime_error("Textur " + std::to_string(i) + ": unbekanntes Format " + std::to_string(t.format));
    std::vector<uint8_t> packed = pak_.read(start, size_t(end - start));
    std::vector<uint8_t> raw = re::zlib_decompress(ByteView(packed.data(), packed.size()), texels * 2, texels * 2);
    if (raw.size() != texels * 2)
        throw std::runtime_error("Textur " + std::to_string(i) + ": entpackt " + std::to_string(raw.size()) +
                                 " statt " + std::to_string(texels * 2) + " Byte");
    Image img(t.width, t.height);
    for (size_t p = 0; p < texels; ++p) img.pixels[p] = argb4444_to_8888(uint16_t(raw[2 * p] | (raw[2 * p + 1] << 8)));
    return img;
}

int TextureArchive::find(const std::string& name) const {
    auto it = by_name_.find(to_upper_ascii(name));
    return it == by_name_.end() ? -1 : int(it->second);
}

}  // namespace sacred
