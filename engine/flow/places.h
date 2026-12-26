#pragma once
// Destinations of the Teleporter tab (docs/module-ui.md "Internes Menü"), built from the game data, never typed in:
// the waystones of the world map (map_data.h), one spot per area of the main world (sectors.keyx +0x2C0) and one per
// separate block of sectors (every cave, cellar and dungeon), named after the script position that leads into it
// (DefPos.bin). Pure logic without files.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sacred::flow {

enum class PlaceGroup : uint8_t { Waystone, Surface, Interior };

struct Place {
    PlaceGroup group = PlaceGroup::Waystone;
    std::string name;
    int x = 0, y = 0;  // cell; the hero lands on the nearest free one (free_spot)
};

struct SectorPoint {
    int x = 0, y = 0;  // sector in the 100 x 100 grid
    uint8_t area = 0;
};

struct NamedPosition {
    std::string name;
    int x = 0, y = 0;  // cell
};

// The main world is the largest block of neighbouring sectors. Order: the waystones, the areas of the main world by
// number, the other blocks by name.
std::vector<Place> build_places(const std::vector<SectorPoint>& sectors, const std::vector<NamedPosition>& positions);

// Nearest cell around (x, y), at most radius cells away, from which the hero can walk at least 64 cells (not a
// pocket between walls). false: none, x and y unchanged.
bool free_spot(const std::function<bool(int, int)>& walkable, int& x, int& y, int radius = 160);

}  // namespace sacred::flow
