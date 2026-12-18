#pragma once
// Making the two CSV layers of a new map: one ground tile everywhere, no props.
#include "MapCatalog.hpp"

#include <string>

struct NewMap {
    std::string name;
    int w = 16, h = 10;
    int tile = 0;
};

namespace NewMaps {
constexpr int MAX_SIDE = 200;
// "" if it can be made; else what is wrong with it. Names are compared in any
// case, as Windows does with files.
std::string Problem(const NewMap& map, const MapCatalog& catalog);
// Never replaces a file. Leaves nothing behind if it fails.
bool Create(const NewMap& map, const MapCatalog& catalog, std::string& error);
}  // namespace NewMaps
