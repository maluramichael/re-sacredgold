#include "model/mdl.h"

#include <stdexcept>

#include "assets/texture.h"
#include "core/file.h"
#include "core/log.h"
#include "mods/mod_set.h"

namespace sacred {

ModelPak::ModelPak(const std::string& path) : pak_(path) {
    if (pak_.magic() != "MDL") throw std::runtime_error("keine MDL-Datei: " + path);
    ByteView h = pak_.header();
    models_ = h.read<uint32_t>(0x08);
    motions_ = h.read<uint32_t>(0x0C);
    model_desc_size_ = h.read<uint32_t>(0x10);
    motion_desc_size_ = h.read<uint32_t>(0x14);
    header_x_ = h.read<uint32_t>(0x18);
    if (uint64_t(models_) + motions_ != pak_.count() || model_desc_size_ != kModelDescSize ||
        motion_desc_size_ != kMotionDescSize)
        throw std::runtime_error("MDL-Kopf unerwartet: " + path);

    entries_.resize(pak_.count());
    for (uint32_t i = 0; i < pak_.count(); ++i) {
        const PakEntry& pe = pak_.entry(i);
        MdlEntry& e = entries_[i];
        e.dir_flags = pe.flags;
        e.offset = pe.offset;
        e.dir_size = pe.size;
        e.is_model = i < models_;
        const uint32_t desc = e.is_model ? model_desc_size_ : motion_desc_size_;
        if (uint64_t(pe.offset) + desc > pak_.file_size())
            throw std::runtime_error("MDL-Eintrag " + std::to_string(i) + " hinter dem Dateiende: " + path);
        // Bei Bewegungen reicht der gemeinsame Anfang, bei Modellen braucht es Plätze und Maßstab.
        const std::vector<uint8_t> raw = pak_.read(pe.offset, e.is_model ? desc : 48);
        ByteView v(raw.data(), raw.size());
        e.name = v.read_string(0, 32);
        e.marker = v.read<uint32_t>(32);
        e.data_offset = v.read<uint32_t>(36);
        e.data_size = v.read<uint32_t>(40);
        e.flags = v.read<uint16_t>(44);
        if (e.data_size &&
            (e.data_offset != pe.offset + desc || uint64_t(e.data_offset) + e.data_size > pak_.file_size()))
            throw std::runtime_error("MDL-Eintrag " + std::to_string(i) + " (" + e.name + "): Datenoffset passt nicht");
        if (e.is_model) {
            e.slots.resize(256);
            for (uint32_t s = 0; s < 256; ++s) e.slots[s] = v.read<uint32_t>(0x70 + s * 4);
            for (int k = 0; k < 3; ++k) e.scale[k] = v.read<float>(0x470 + size_t(k) * 4);
        }
    }
    // Ersatz aus Mods (models/<Name>.grn), für alle Einträge dieses Namens.
    const std::shared_ptr<const ModSet> mods = active_mods();
    if (mods->model_count() == 0) return;
    for (uint32_t i = 0; i < count(); ++i) {
        if (entries_[i].name.empty()) continue;
        if (const ModFile* f = mods->model(entries_[i].name)) loose_[i] = f->path;
    }
    if (!loose_.empty())
        log_line("Mods: %zu Einträge in %s durch lose Granny-Dateien ersetzt", loose_.size(), path.c_str());
}

const MdlEntry& ModelPak::entry(uint32_t i) const {
    if (i >= entries_.size()) throw std::out_of_range("MDL-Eintrag " + std::to_string(i) + " fehlt in " + pak_.path());
    return entries_[i];
}

int ModelPak::motion_entry(uint32_t ordinal) const {
    if (ordinal >= motions_) return -1;
    return int(models_ + ordinal);
}

int ModelPak::find(const std::string& name, bool models) const {
    std::string want = to_upper_ascii(name);
    if (want.size() < 4 || want.compare(want.size() - 4, 4, ".GRN") != 0) want += ".GRN";
    if (want.size() > 32) want.resize(32);  // Namen sind auf 32 Zeichen gekürzt (siehe Konstruktor)
    const uint32_t first = models ? 0 : models_, last = models ? models_ : count();
    for (uint32_t i = first; i < last; ++i)
        if (to_upper_ascii(entries_[i].name) == want) return int(i);
    return -1;
}

std::vector<uint8_t> ModelPak::read_grn(uint32_t i) const {
    const MdlEntry& e = entry(i);
    auto loose = loose_.find(i);
    if (loose != loose_.end()) return read_file(loose->second);
    if (!e.data_size) return {};
    return pak_.read(e.data_offset, e.data_size);
}

}  // namespace sacred
