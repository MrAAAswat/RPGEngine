#pragma once
// Adding props to props.json and ground tiles to tiles.json, and changing the
// ones added this way (ids 600-899). The rest of the file keeps its text.
#include "MapCatalog.hpp"
#include "PngIO.hpp"

#include <string>
#include <vector>

struct AssetForm {
    enum Kind {
        FLAT,          // on the floor; can be walked on
        SOLID,         // stands up; blocks the cell its id is in
        WALK_THROUGH   // stands up, but doesn't block
    };
    bool ground = false;   // a ground tile: FLAT or SOLID, without a name or a position
    int id = 0;            // 0: a new one
    std::string image;     // a file in Resources/props or Resources/tiles
    std::string name;
    Kind kind = SOLID;
    int right = 0, up = 0;   // from the cell's centre, in pixels of the image
};

namespace AssetRegistry {
constexpr int FIRST_ID = 600, LAST_ID = 899;   // nothing else uses these

struct ImageFile {
    std::string name;
    bool used = false;   // an entry shows it already
};
// The PNGs an entry can show; unused ones first, then by name.
std::vector<ImageFile> Images(const MapCatalog& catalog, bool ground);
int FreeId(const MapCatalog& catalog, bool ground);   // 0 if there is none
// "" if it can be saved; else what is wrong with it.
std::string Problem(const AssetForm& form, const MapCatalog& catalog, ImageSource& images);

// Can the form change this entry? Only ones it made, with one image.
bool CanChange(const CatalogEntry& e);
AssetForm FormOf(const CatalogEntry& e);

// `text` (props.json or tiles.json) with the form's entry added, or changed if
// the id is there; fields the form doesn't know are kept. False, with `error`,
// unless the result reads back as the old list with just that entry different.
bool Write(const std::string& text, const AssetForm& form, std::string& out, std::string& error);
}  // namespace AssetRegistry
