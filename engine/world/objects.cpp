#include "world/objects.h"

#include <cstring>

namespace sacred {

StaticObject parse_static(ByteView r) {
    StaticObject s;
    s.index = r.read<uint32_t>(0x00);
    s.type = r.read<uint32_t>(0x04);
    s.flags = r.read<uint32_t>(0x08);
    s.sector_id = r.read<uint16_t>(0x0C);
    s.x = r.read<int32_t>(0x0E);
    s.y = r.read<int32_t>(0x12);
    s.first_child = r.read<uint32_t>(0x17);
    s.parent = r.read<uint32_t>(0x1B);
    s.next = r.read<uint32_t>(0x1F);
    s.trigger = r.read<uint32_t>(0x27);
    s.mask = r.read<uint16_t>(0x2B);
    s.floor_layer = r.read<uint8_t>(0x2D);
    for (size_t i = 0; i < 5; ++i) s.mini[i] = r.read<uint8_t>(0x2E + i);
    s.floor_height = r.read<uint8_t>(0x33);
    return s;
}

FloorPatch parse_floor(ByteView r) {
    FloorPatch f;
    f.index = r.read<uint32_t>(0x00);
    const uint32_t tiles = r.read<uint32_t>(0x04);
    f.art = tiles & 0x1FFFFu;
    f.mask = tiles >> 17;
    f.fill = r.read<uint32_t>(0x08);
    f.next = r.read<uint32_t>(0x0C);
    return f;
}

StaticObject StaticArchive::get(uint32_t i) const {
    return parse_static(file_.record(i));
}

FloorPatch FloorArchive::get(uint32_t i) const {
    return parse_floor(file_.record(i));
}

}  // namespace sacred
