#include "assets/texture.h"

#include <stdexcept>

#include "core/inflate.h"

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
}

const TextureInfo& TextureArchive::info(uint32_t i) const {
    if (i >= infos_.size()) throw std::out_of_range("Textur " + std::to_string(i) + " fehlt");
    return infos_[i];
}

Image TextureArchive::decode(uint32_t i) const {
    const TextureInfo& t = info(i);
    const PakEntry& e = pak_.entry(i);
    const size_t texels = size_t(t.width) * size_t(t.height);
    if (t.format == kTexEmpty || texels == 0) return {};
    const uint64_t start = uint64_t(e.offset) + kEntryHeader;
    const uint64_t end = pak_.physical_end(i);
    if (end < start) throw std::runtime_error("Textur " + std::to_string(i) + ": Eintrag kürzer als der Kopf");
    Image img(t.width, t.height);
    if (t.format == kTexArgb8888) {
        // Bytes B, G, R, A je Pixel: genau 0xAARRGGBB als u32 little-endian.
        if (end - start < texels * 4) throw std::runtime_error("Textur " + std::to_string(i) + ": Daten zu kurz");
        pak_.read(start, img.pixels.data(), texels * 4);
        return img;
    }
    if (t.format != kTexArgb4444Zlib)
        throw std::runtime_error("Textur " + std::to_string(i) + ": unbekanntes Format " + std::to_string(t.format));
    std::vector<uint8_t> packed = pak_.read(start, size_t(end - start));
    std::vector<uint8_t> raw = zlib_decompress(ByteView(packed.data(), packed.size()), texels * 2);
    if (raw.size() != texels * 2)
        throw std::runtime_error("Textur " + std::to_string(i) + ": entpackt " + std::to_string(raw.size()) +
                                 " statt " + std::to_string(texels * 2) + " Byte");
    for (size_t p = 0; p < texels; ++p) img.pixels[p] = argb4444_to_8888(uint16_t(raw[2 * p] | (raw[2 * p + 1] << 8)));
    return img;
}

int TextureArchive::find(const std::string& name) const {
    auto it = by_name_.find(to_upper_ascii(name));
    return it == by_name_.end() ? -1 : int(it->second);
}

}  // namespace sacred
