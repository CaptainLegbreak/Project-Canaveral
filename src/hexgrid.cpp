#include "hexgrid.h"

#include <cmath>
#include <cstdlib>

namespace canaveral {

namespace {

// Floor division, so negative columns place correctly too.
int floorDiv(int a, int b) { return (a >= 0) ? a / b : -((-a + b - 1) / b); }

// Neighbour offsets in (x, y), indexed by the parity of x and the direction.
constexpr int kStep[2][kHexDirCount][2] = {
    // even x
    {{-1, 0}, {-1, 1}, {0, 1}, {1, 1}, {1, 0}, {0, -1}},
    // odd x
    {{-1, -1}, {-1, 0}, {0, 1}, {1, 0}, {1, -1}, {0, -1}},
};

// Cube coordinates for distances: columns are screen columns (width - 1 - x).
struct Cube {
    int q, r, s;
};

}  // namespace

AxialHex axialStep(HexDir d) {
    static const AxialHex kStep[kHexDirCount] = {{-1, 0}, {-1, 1}, {0, 1}, {1, 0}, {1, -1}, {0, -1}};
    return kStep[static_cast<int>(d)];
}

ScreenPos axialToScreen(AxialHex a, int width) {
    // Anchored on hex (0, 0) (axial (0, 0)), whose column is width - 1.
    const int column = width - 1;
    const int pairs = column >= 0 ? column / 2 : -((-column + 1) / 2);
    const bool odd = (column - pairs * 2) != 0;
    ScreenPos s{48 * pairs + (odd ? 32 : 0), -12 * pairs};
    s.x += -16 * a.q + 16 * a.r;
    s.y += 12 * a.q + 12 * a.r;
    return s;
}

ScreenPos HexGrid::toScreen(HexPos p) const {
    const int column = width_ - 1 - p.x;
    const int pairs = floorDiv(column, 2);
    const bool odd = (column - pairs * 2) != 0;
    ScreenPos s;
    s.x = 48 * pairs + (odd ? 32 : 0) + 16 * p.y;
    s.y = -12 * pairs + 12 * p.y;
    return s;
}

ScreenPos HexGrid::centerOnScreen(HexPos p) const {
    ScreenPos s = toScreen(p);
    s.x += kHexWidth / 2;
    s.y += kHexHeight / 2;
    return s;
}

HexPos HexGrid::fromScreen(ScreenPos s) const {
    // Invert the even-column placement to get a close guess, then take the nearest centre among its neighbourhood.
    // A hex is wider than it is tall (32 x 16), so distances are measured with y doubled.
    const double sx = s.x - kHexWidth / 2.0;
    const double sy = s.y - kHexHeight / 2.0;
    // sx = 24*c + 16*y, sy = -6*c + 12*y  (c = column, averaged over parity)
    const double c = (sx * 12.0 - sy * 16.0) / (24.0 * 12.0 + 6.0 * 16.0);
    const double y = (sy + 6.0 * c) / 12.0;
    const int c0 = static_cast<int>(std::lround(c));
    const int y0 = static_cast<int>(std::lround(y));
    HexPos best{-1, -1};
    long bestDist = -1;
    for (int dc = -2; dc <= 2; ++dc) {
        for (int dy = -2; dy <= 2; ++dy) {
            const HexPos p{width_ - 1 - (c0 + dc), y0 + dy};
            const ScreenPos ctr = centerOnScreen(p);
            const long ex = ctr.x - s.x;
            const long ey = 2L * (ctr.y - s.y);
            const long d = ex * ex + ey * ey;
            if (bestDist < 0 || d < bestDist) {
                bestDist = d;
                best = p;
            }
        }
    }
    return contains(best) ? best : HexPos{-1, -1};
}

HexPos HexGrid::neighbor(HexPos p, HexDir d) const {
    const int parity = p.x & 1;
    const int i = static_cast<int>(d);
    return {p.x + kStep[parity][i][0], p.y + kStep[parity][i][1]};
}

HexPos HexGrid::step(HexPos p, HexDir d, int distance) const {
    for (int i = 0; i < distance; ++i) {
        const HexPos n = neighbor(p, d);
        if (!contains(n)) break;
        p = n;
    }
    return p;
}

int HexGrid::distance(HexPos a, HexPos b) const {
    // Columns where odd x is shifted: convert both to cube coordinates and take the cube distance.
    auto toCube = [](HexPos p) {
        const int q = -p.x;  // columns run against x
        const int r = p.y + (p.x - (p.x & 1)) / 2;
        return Cube{q, r, -q - r};
    };
    const Cube ca = toCube(a), cb = toCube(b);
    return (std::abs(ca.q - cb.q) + std::abs(ca.r - cb.r) + std::abs(ca.s - cb.s)) / 2;
}

HexDir HexGrid::direction(HexPos a, HexPos b) const {
    const ScreenPos sa = toScreen(a), sb = toScreen(b);
    const int dx = sb.x - sa.x;
    const int dy = sb.y - sa.y;  // screen y grows downward
    if (dx == 0) return dy < 0 ? HexDir::NE : HexDir::SE;
    // Angle measured clockwise from straight up, split into six 60-degree sectors starting at north-east.
    const double up = std::atan2(static_cast<double>(dx), static_cast<double>(-dy)) * 180.0 / 3.14159265358979323846;
    double clockwise = up < 0 ? up + 360.0 : up;
    int sector = static_cast<int>(clockwise / 60.0);
    if (sector >= kHexDirCount) sector = kHexDirCount - 1;
    return static_cast<HexDir>(sector);
}

}  // namespace canaveral
