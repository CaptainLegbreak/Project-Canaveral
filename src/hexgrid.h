// Fallout's hex grid: tile numbering, screen placement, the six directions and distances.
//
// A map elevation is a grid of 200 x 200 hexes. A tile number is y * width + x. Fallout counts x from the right, so
// screen columns run the other way (column = width - 1 - x). Each hex is drawn in a 32 x 16 box; two columns
// advance 48 pixels right and 12 pixels up, one row advances 16 right and 12 down, and odd columns sit 32 pixels to
// the right of the even column before them. Directions are numbered 0..5 clockwise from north-east, as in Fallout.
#pragma once

namespace canaveral {

enum class HexDir : int { NE = 0, E = 1, SE = 2, SW = 3, W = 4, NW = 5 };
constexpr int kHexDirCount = 6;

struct HexPos {
    int x = 0;
    int y = 0;
    bool operator==(const HexPos& o) const { return x == o.x && y == o.y; }
    bool operator!=(const HexPos& o) const { return !(*this == o); }
};

struct ScreenPos {
    int x = 0;
    int y = 0;
};

// Axial hex coordinates: q is Fallout's x, r is y - ceil(x / 2). In these, the six neighbours are the square-grid
// steps (+1, 0), (-1, 0), (0, +1), (0, -1), (+1, -1), (-1, +1), with no shifting between columns, so a square
// grid's collision and pathing work on hexes with the (+1, +1) and (-1, -1) diagonals turned off. The screen position
// is linear: each q step moves 16 pixels left and 12 down, each r step 16 right and 12 down.
struct AxialHex {
    int q = 0;
    int r = 0;
    bool operator==(const AxialHex& o) const { return q == o.q && r == o.r; }
};

inline AxialHex toAxial(HexPos p) { return {p.x, p.y - (p.x + 1) / 2}; }
inline HexPos fromAxial(AxialHex a) { return {a.q, a.r + (a.q + 1) / 2}; }
// The axial step for each of Fallout's six directions.
AxialHex axialStep(HexDir d);
// Screen position of a hex's box corner from axial coordinates, the same as HexGrid::toScreen for a grid of `width`.
ScreenPos axialToScreen(AxialHex a, int width = 200);

class HexGrid {
public:
    static constexpr int kDefaultSize = 200;
    static constexpr int kHexWidth = 32;   // the box a hex is drawn in
    static constexpr int kHexHeight = 16;

    explicit HexGrid(int width = kDefaultSize, int height = kDefaultSize) : width_(width), height_(height) {}

    int width() const { return width_; }
    int height() const { return height_; }
    int tileCount() const { return width_ * height_; }

    bool contains(HexPos p) const { return p.x >= 0 && p.x < width_ && p.y >= 0 && p.y < height_; }
    bool validTile(int tile) const { return tile >= 0 && tile < tileCount(); }
    int tileOf(HexPos p) const { return p.y * width_ + p.x; }
    HexPos posOf(int tile) const { return {tile % width_, tile / width_}; }

    // Top-left corner of the hex's 32 x 16 box, with tile 0's column/row as the origin.
    ScreenPos toScreen(HexPos p) const;
    ScreenPos centerOnScreen(HexPos p) const;
    // The hex whose centre is nearest the screen point; {-1,-1} when that hex is off the grid.
    HexPos fromScreen(ScreenPos s) const;

    // The neighbour in a direction (may be off the grid: check contains()).
    HexPos neighbor(HexPos p, HexDir d) const;
    // Steps along one direction, stopping at the grid's edge like Fallout does.
    HexPos step(HexPos p, HexDir d, int distance) const;
    // Fewest steps between two hexes.
    int distance(HexPos a, HexPos b) const;
    // Which of the six directions points from a to b, by screen angle in 60-degree sectors
    // (straight up is NE, straight down is SE, as in Fallout).
    HexDir direction(HexPos a, HexPos b) const;

private:
    int width_;
    int height_;
};

}  // namespace canaveral
