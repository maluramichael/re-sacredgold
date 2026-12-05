#include "assets/pak.h"

#include <algorithm>
#include <stdexcept>

namespace sacred {

bool pak_magic_is_fixed_record(const std::string& magic) {
    // creature.pak (CIF), weapon.pak (WPN), MOTIONS.PAK (MHP), sectors.keyx (WLK): Datensätze ab 0x100,
    // kein Verzeichnis (OpenSacred docs/02 §1, an den Dateien nachgerechnet in test_assets).
    return magic == "CIF" || magic == "WPN" || magic == "MHP" || magic == "WLK";
}

PakFile::PakFile(const std::string& path) : file_(std::make_unique<RandomAccessFile>(path)) {
    if (file_->size() < kHeaderSize) throw std::runtime_error("PAK zu klein: " + path);
    header_ = file_->read_at(0, kHeaderSize);
    ByteView h(header_.data(), header_.size());
    magic_ = std::string(reinterpret_cast<const char*>(header_.data()), 3);
    version_ = h.read<uint8_t>(3);
    count_ = h.read<uint32_t>(4);
    if (pak_magic_is_fixed_record(magic_)) return;

    const uint64_t index_end = kHeaderSize + uint64_t(count_) * 12;
    if (index_end > file_->size()) throw std::runtime_error("PAK-Verzeichnis länger als die Datei: " + path);
    std::vector<uint8_t> raw = file_->read_at(kHeaderSize, size_t(count_) * 12);
    ByteView v(raw.data(), raw.size());
    entries_.resize(count_);
    for (uint32_t i = 0; i < count_; ++i) {
        entries_[i].flags = v.read<uint32_t>(size_t(i) * 12);
        entries_[i].offset = v.read<uint32_t>(size_t(i) * 12 + 4);
        entries_[i].size = v.read<uint32_t>(size_t(i) * 12 + 8);
    }
    // Leere Einträge zeigen auf 0 oder auf das Verzeichnisende, beides taugt nicht als Grenze.
    for (const PakEntry& e : entries_)
        if (e.offset >= index_end && e.offset < file_->size()) sorted_offsets_.push_back(e.offset);
    std::sort(sorted_offsets_.begin(), sorted_offsets_.end());
    sorted_offsets_.erase(std::unique(sorted_offsets_.begin(), sorted_offsets_.end()), sorted_offsets_.end());
}

const PakEntry& PakFile::entry(uint32_t i) const {
    if (i >= entries_.size()) throw std::out_of_range("PAK-Eintrag " + std::to_string(i) + " fehlt in " + path());
    return entries_[i];
}

uint64_t PakFile::physical_end(uint32_t i) const {
    const PakEntry& e = entry(i);
    auto it = std::upper_bound(sorted_offsets_.begin(), sorted_offsets_.end(), e.offset);
    return it == sorted_offsets_.end() ? file_->size() : uint64_t(*it);
}

std::vector<uint8_t> PakFile::read_physical(uint32_t i) const {
    const PakEntry& e = entry(i);
    if (e.offset >= file_->size()) return {};
    return file_->read_at(e.offset, size_t(physical_end(i) - e.offset));
}

size_t PakFile::fixed_stride() const {
    if (count_ == 0) return 0;
    return size_t((file_->size() - kHeaderSize) / count_);
}

}  // namespace sacred
