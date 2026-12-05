// Fallout 1 and 2 MAP files: the header, the map's variables, and the floor and roof tiles of each elevation.
// Scripts and objects come after these in the file and are read separately (falloutmap_objects, to come).
//
// Floors and roofs sit on a 100 x 100 square grid per elevation; each square covers 2 x 2 hexes. A square holds a
// floor tile and a roof tile, each a number into art\tiles\TILES.LST plus four flag bits. Tile number 1 is Fallout's
// empty tile ("grid000").
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "hexgrid.h"

namespace canaveral {

struct MapSquare {
    uint16_t floor = 1;
    uint8_t floorFlags = 0;
    uint16_t roof = 1;
    uint8_t roofFlags = 0;
};

struct FalloutMap {
    static constexpr int kElevations = 3;
    static constexpr int kSquareSize = 100;

    int version = 0;  // 19: Fallout 1, 20: Fallout 2
    std::string name;
    int entranceTile = 0;
    int entranceElevation = 0;
    int entranceRotation = 0;
    int scriptIndex = -1;
    int flags = 0;
    int darkness = 0;
    std::vector<int32_t> globalVars;
    std::vector<int32_t> localVars;
    std::array<bool, kElevations> hasElevation{};
    std::array<std::vector<MapSquare>, kElevations> squares;  // 100 * 100 each, when present
    size_t scriptsOffset = 0;  // where the script lists begin in the file

    bool isFallout2() const { return version == 20; }
};

// False (and an explanation) when the data isn't a Fallout 1 or 2 map.
bool parseMapTiles(const std::vector<uint8_t>& data, FalloutMap* out, std::string* error = nullptr);

// Top-left corner of a square's floor tile (80 x 36) and roof tile, in the same screen frame as HexGrid::toScreen.
ScreenPos floorToScreen(int squareX, int squareY);
ScreenPos roofToScreen(int squareX, int squareY);

// Reads a Fallout .LST file (one name per line, anything after whitespace or ';' ignored).
std::vector<std::string> parseList(const std::vector<uint8_t>& data);

}  // namespace canaveral
