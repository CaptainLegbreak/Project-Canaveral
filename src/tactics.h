// Fallout Tactics sprites (.spr inside the .bos archives), adapted from FreeFT (see NOTICE-FREEFT.txt).
// This file is under the GPL-3.0 (LICENSE-GPL-3.0.txt), not the MIT licence of the rest of the code.
//
// A sprite has sequences (named animations, each a list of frame numbers into a collection, with a few event codes
// mixed in) and collections (the images). A collection holds, for every frame and direction, a rectangle and four
// layered images: base, skin, hair and clothing, each with its own palette, so one sprite can be recoloured per
// character. Images are <zar> run-length data whose runs are transparent, palette indices, indices with alpha, or
// alpha over the image's default colour.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace canaveral {

struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 0;
};

struct ZarImage {
    int width = 0, height = 0;
    int pointX = 0, pointY = 0;  // where the layer sits inside its frame's rectangle
    uint8_t defaultIndex = 0;
    std::vector<uint8_t> runs;  // the <zar> run data, kept packed
    bool empty() const { return width == 0 || height == 0; }
};

struct TacticsCollection {
    std::string name;
    int frameCount = 0, dirCount = 0;
    std::vector<std::array<int, 4>> rects;          // per frame * dirCount + dir: left, top, right, bottom
    std::array<std::vector<Rgba>, 4> palettes;      // base, skin, hair, clothing
    std::vector<ZarImage> images;                   // frameCount * dirCount * 4
    bool frameMajor = false;                        // image order: frame-major ('1') or layer-major ('2')
    const ZarImage& layer(int frame, int dir, int l) const;
};

struct TacticsSequence {
    std::string name;
    std::vector<int> frames;  // frame numbers in the collection (negative: events, already stripped of parameters)
    int collection = -1;
};

struct TacticsSprite {
    int bboxX = 0, bboxY = 0, bboxZ = 0;  // the object's size in world units
    int offsetX = 0, offsetY = 0;
    std::vector<TacticsSequence> sequences;
    std::vector<TacticsCollection> collections;

    int findSequence(const std::string& name) const;
};

// False (with a reason) when the data isn't a Tactics sprite.
bool parseTacticsSprite(const std::vector<uint8_t>& data, TacticsSprite* out, std::string* error = nullptr);

// Draws one frame of a collection (all four layers, each with its palette, alpha-blended) into an RGBA image the
// size of the frame's rectangle. Palettes may be swapped per layer for recolouring (nullptr: the sprite's own).
struct RgbaImage {
    int width = 0, height = 0;
    int left = 0, top = 0;  // the frame rectangle's corner
    std::vector<Rgba> pixels;
};
RgbaImage composeTacticsFrame(const TacticsCollection& c, int frame, int dir,
                              const std::array<const std::vector<Rgba>*, 4>& palettes = {});

}  // namespace canaveral
