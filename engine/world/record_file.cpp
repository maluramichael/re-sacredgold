#include "world/record_file.h"

#include <cstring>
#include <stdexcept>

namespace sacred {

RecordFile::RecordFile(const std::string& path, const char* magic, size_t stride)
    : file_(std::make_unique<RandomAccessFile>(path)), stride_(stride) {
    if (file_->size() < 0x100) throw std::runtime_error("PAK zu klein: " + path);
    std::vector<uint8_t> h = file_->read_at(0, 0x100);
    if (std::memcmp(h.data(), magic, 3) != 0)
        throw std::runtime_error(std::string("keine ") + magic + "-Datei: " + path);
    ByteView v(h.data(), h.size());
    version_ = v.read<uint8_t>(3);
    count_ = v.read<uint32_t>(4);
    data_offset_ = 0x100 + uint64_t(count_) * 12;
    if (data_offset_ + uint64_t(count_) * stride_ != file_->size())
        throw std::runtime_error("Datensätze füllen die Datei nicht genau: " + path);
    // Stichprobe des Verzeichnisses: Anfang, Mitte, Ende liegen dort, wo die feste Länge sie erwartet.
    for (uint32_t i : {0u, count_ / 2, count_ ? count_ - 1 : 0u}) {
        if (i >= count_) continue;
        std::vector<uint8_t> e = read_directory(i, 1);
        const uint32_t off = ByteView(e.data(), e.size()).read<uint32_t>(4);
        if (off != data_offset_ + uint64_t(i) * stride_)
            throw std::runtime_error("Verzeichnis nicht lückenlos: " + path + " Eintrag " + std::to_string(i));
    }
}

std::vector<uint8_t> RecordFile::read_directory(uint32_t first, uint32_t n) const {
    if (uint64_t(first) + n > count_) throw std::out_of_range("Verzeichnis außerhalb: " + path());
    return file_->read_at(0x100 + uint64_t(first) * 12, size_t(n) * 12);
}

const uint8_t* RecordFile::page(uint64_t page_index) const {
    auto it = page_index_.find(page_index);
    if (it != page_index_.end()) {
        pages_.splice(pages_.begin(), pages_, it->second);
        return pages_.front().second.data();
    }
    if (pages_.size() >= kMaxPages) {
        page_index_.erase(pages_.back().first);
        pages_.pop_back();
    }
    pages_.emplace_front(page_index, file_->read_up_to(page_index * kPageSize, kPageSize));
    page_index_[page_index] = pages_.begin();
    return pages_.front().second.data();
}

ByteView RecordFile::record(uint32_t i) const {
    if (i >= count_) throw std::out_of_range("Datensatz " + std::to_string(i) + " fehlt in " + path());
    const uint64_t pos = data_offset_ + uint64_t(i) * stride_;
    const uint64_t first = pos / kPageSize, last = (pos + stride_ - 1) / kPageSize;
    if (first == last) return ByteView(page(first) + (pos - first * kPageSize), stride_);
    straddle_.resize(stride_);
    const size_t head = size_t(kPageSize - (pos - first * kPageSize));
    std::memcpy(straddle_.data(), page(first) + (pos - first * kPageSize), head);
    std::memcpy(straddle_.data() + head, page(last), stride_ - head);
    return ByteView(straddle_.data(), stride_);
}

}  // namespace sacred
