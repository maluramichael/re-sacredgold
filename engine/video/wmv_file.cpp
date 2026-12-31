#include "video/wmv_file.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <vector>

#include "core/bytes.h"
#include "core/file.h"

namespace sacred {
namespace {

// Object ids of the ASF container (WMV).
using Guid = std::array<uint8_t, 16>;
constexpr Guid kHeaderObject = {0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
                                0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
constexpr Guid kFileProperties = {0xA1, 0xDC, 0xAB, 0x8C, 0x47, 0xA9, 0xCF, 0x11,
                                  0x8E, 0xE4, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};

constexpr size_t kHeaderRead = 64 * 1024;  // the film properties lie in the first few hundred bytes
constexpr size_t kObjectHead = 24;         // id and 64 bit size
constexpr size_t kFirstObject = 30;        // header object: head, number of objects, two reserved bytes
// Fields of the file properties object.
constexpr size_t kFileSizeAt = 40;
constexpr size_t kFlagsAt = 88;
constexpr size_t kPropertiesSize = 104;
constexpr uint32_t kBroadcast = 1;  // the file size is not filled in

bool is_object(ByteView head, size_t at, const Guid& id) {
    return std::memcmp(head.sub(at, id.size()).data, id.data(), id.size()) == 0;
}

std::string check_header(ByteView head, uint64_t file_size) {
    if (head.size < kFirstObject || !is_object(head, 0, kHeaderObject)) return "not a WMV file";
    for (size_t at = kFirstObject; head.size - at >= kObjectHead;) {
        const uint64_t size = head.read<uint64_t>(at + 16);
        if (is_object(head, at, kFileProperties)) {
            if (size < kPropertiesSize || head.size - at < kPropertiesSize) break;
            if (head.read<uint32_t>(at + kFlagsAt) & kBroadcast) return "";
            const uint64_t wanted = head.read<uint64_t>(at + kFileSizeAt);
            if (file_size >= wanted) return "";
            return "file is cut short, " + std::to_string(file_size) + " of " + std::to_string(wanted) + " bytes";
        }
        if (size < kObjectHead || size > head.size - at) break;
        at += size_t(size);
    }
    return "";  // nothing to judge by, the player decides
}

}  // namespace

std::string wmv_fault(const std::string& path) {
    try {
        const RandomAccessFile file(path);
        const std::vector<uint8_t> head = file.read_up_to(0, kHeaderRead);
        return check_header(ByteView(head.data(), head.size()), file.size());
    } catch (const std::exception& e) {
        return e.what();
    }
}

}  // namespace sacred
