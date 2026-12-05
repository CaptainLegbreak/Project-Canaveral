// Fallout's FRM sprites and its 256-colour palette.
//
// An FRM holds up to six directions (one per hex direction) with the same number of frames each; a sprite with one
// direction's data repeats it for all six. Each frame has its size, a per-frame offset added to the running position
// of the animation, and one palette index per pixel (0 is transparent). Death animations of critters are stored one
// direction per file (.FR0 to .FR5).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace canaveral {

struct FrmFrame {
    int width = 0;
    int height = 0;
    int offsetX = 0;  // added to the previous frame's position as the animation plays
    int offsetY = 0;
    std::vector<uint8_t> pixels;  // width * height palette indices, row by row
};

struct Frm {
    int fps = 10;
    int actionFrame = 0;  // the frame on which the action (hit, shot, pickup) happens
    int framesPerDirection = 0;
    std::array<int, 6> shiftX{};  // where the sprite's bottom centre sits relative to its hex, per direction
    std::array<int, 6> shiftY{};
    std::array<std::vector<FrmFrame>, 6> directions;
};

// False when the data isn't a well-formed FRM.
bool parseFrm(const std::vector<uint8_t>& data, Frm* out);

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

// COLOR.PAL: 256 entries of three 6-bit values (0..63), scaled to 8 bits. Values above 63 mark Fallout's animated
// colours (fire, monitors, water); they come out clamped here and are animated by the renderer.
bool parsePalette(const std::vector<uint8_t>& data, std::array<Rgb, 256>* out);

}  // namespace canaveral
