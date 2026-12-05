// Fallout's bitmap fonts (FONT0.FON .. FONT5.FON in master.dat): one bit per pixel, a fixed height and a width per
// glyph. Used to draw text over previews the way the game floats lines over critters' heads.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "frm.h"
#include "maprender.h"

namespace canaveral {

struct FonGlyph {
    int width = 0;
    int offset = 0;  // into the bitmap data
};

struct Font {
    int height = 0;
    int spacing = 0;
    std::vector<FonGlyph> glyphs;
    std::vector<uint8_t> bits;

    int textWidth(const std::string& s) const;
    // Draws `s` with its top-left at (x, y) in the image's pixels, in `color` with a one-pixel dark outline.
    void draw(Image& img, int x, int y, const std::string& s, Rgb color, Rgb outline = {0, 0, 0}) const;
};

bool parseFon(const std::vector<uint8_t>& data, Font* out);

}  // namespace canaveral
