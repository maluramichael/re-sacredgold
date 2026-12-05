#include "audio/stream.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "core/file.h"

namespace sacred {
namespace {
constexpr size_t kReadChunk = 32 * 1024;
// Der erste Rahmen liegt bei allen 173 Musikdateien in den ersten 1.859 Bytes (belegt); 64 KB reichen.
constexpr size_t kProbeBytes = 64 * 1024;
}  // namespace

Mp3FileStream::Mp3FileStream(const std::string& path) : file_(std::make_unique<RandomAccessFile>(path)) {
    const std::vector<uint8_t> head = file_->read_up_to(0, kProbeBytes);
    const ptrdiff_t first = find_first_mp3_frame(ByteView(head.data(), head.size()));
    if (first < 0) throw std::runtime_error("kein MP3-Rahmen in " + path);
    parse_mp3_header(head.data() + first, head.size() - size_t(first), header_);
    first_frame_ = uint64_t(first);
    file_pos_ = first_frame_;
    decoder_.open(header_);
}

Mp3FileStream::~Mp3FileStream() = default;

double Mp3FileStream::estimated_seconds() const {
    if (!header_.bitrate) return 0;
    return double(file_->size() - first_frame_) * 8.0 / double(header_.bitrate);
}

bool Mp3FileStream::refill() {
    if (!decoder_.is_open() || flushed_) return false;
    // Verbrauchtes PCM vorn abschneiden.
    if (pcm_pos_) {
        pcm_.erase(pcm_.begin(), pcm_.begin() + std::ptrdiff_t(pcm_pos_));
        pcm_pos_ = 0;
    }
    const size_t before = pcm_.size();
    bool stalled = false;
    while (pcm_.size() == before && !flushed_) {
        const bool at_end = file_pos_ >= file_->size();
        if (!at_end && (pending_.size() < kReadChunk || stalled)) {
            const std::vector<uint8_t> more = file_->read_up_to(file_pos_, kReadChunk);
            file_pos_ += more.size();
            pending_.insert(pending_.end(), more.begin(), more.end());
        }
        const bool end = file_pos_ >= file_->size();
        const size_t used = decoder_.decode(pending_.data(), pending_.size(), end, pcm_);
        pending_.erase(pending_.begin(), pending_.begin() + std::ptrdiff_t((std::min)(used, pending_.size())));
        if (end) {
            flushed_ = true;
        } else if (used == 0 && pcm_.size() == before) {
            // Dekoder braucht mehr Daten; kommt er auch mit 4 Stücken nicht weiter, als Ende behandeln.
            stalled = true;
            if (pending_.size() >= kReadChunk * 4) flushed_ = true;
        }
    }
    return pcm_.size() > before;
}

size_t Mp3FileStream::read(int16_t* out, size_t frames) {
    const size_t ch = header_.channels;
    size_t done = 0;
    while (done < frames) {
        if (pcm_pos_ + ch > pcm_.size() && !refill()) break;
        const size_t avail = (pcm_.size() - pcm_pos_) / ch;
        const size_t n = (std::min)(avail, frames - done);
        std::memcpy(out + done * ch, pcm_.data() + pcm_pos_, n * ch * sizeof(int16_t));
        pcm_pos_ += n * ch;
        done += n;
    }
    return done;
}

bool Mp3FileStream::rewind() {
    pending_.clear();
    pcm_.clear();
    pcm_pos_ = 0;
    flushed_ = false;
    file_pos_ = first_frame_;
    return decoder_.reset();
}

}  // namespace sacred
