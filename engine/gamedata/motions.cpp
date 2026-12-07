#include "gamedata/motions.h"

#include <cstring>

#include "core/file.h"
#include "gamedata/fixed_table.h"

namespace sacred {

MotionParams MotionParams::parse(ByteView rec) {
    MotionParams r;
    std::memcpy(r.raw.data(), rec.sub(0, kSize).data, kSize);
    r.index = rec.read<uint16_t>(0x00);
    r.word_02 = rec.read<uint16_t>(0x02);
    r.index2 = rec.read<uint16_t>(0x04);
    r.value_06 = rec.read<uint16_t>(0x06);
    for (int i = 0; i < 4; ++i) r.floats_46[i] = rec.read<float>(0x46 + 4 * i);
    for (int i = 0; i < 9; ++i) r.floats_62[i] = rec.read<float>(0x62 + 4 * i);
    r.word_be = rec.read<uint16_t>(0xBE);
    return r;
}

MotionTable MotionTable::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    return parse({data.data(), data.size()});
}

MotionTable MotionTable::parse(ByteView file) {
    const FixedTableHeader h = read_fixed_header(file, "MHP", 1, MotionParams::kSize);
    MotionTable t;
    t.records_.reserve(h.count);
    for (uint32_t i = 0; i < h.count; ++i)
        t.records_.push_back(
            MotionParams::parse(file.sub(0x100 + size_t(i) * MotionParams::kSize, MotionParams::kSize)));
    return t;
}

}  // namespace sacred
