// Diablo II's archives (MPQ) and its UI sprites (DC6) and palettes: Canaveral wears Diablo II's interface (the owner's
// ruling, Dec 6: "a Diablo style game with a Fallout skin"), read from the player's own Diablo II install. Our own
// reader of the documented formats: hash and block tables, encrypted tables and files, sectors compressed with zlib
// or PKWARE DCL (blast.c, zlib licence). Nothing of the game ships with Canaveral.
#pragma once

#include <array>
#include <fstream>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "maprender.h"

namespace canaveral {

class MpqArchive {
public:
    static std::unique_ptr<MpqArchive> open(const std::string& path);
    // A file by its path inside the archive ("data\\global\\ui\\PANEL\\invchar6.dc6"; case and slashes don't matter).
    bool read(const std::string& name, std::vector<uint8_t>* out) const;
    bool has(const std::string& name) const;

private:
    struct Hash { uint32_t a, b; uint16_t locale, platform; uint32_t block; };
    struct Block { uint32_t offset, packed, size, flags; };
    const Hash* find(const std::string& name) const;
    bool readAt(uint64_t at, size_t n, std::vector<uint8_t>* out) const;  // bytes from the archive file
    mutable std::ifstream file_;
    uint64_t fileSize_ = 0;
    uint32_t base_ = 0, sectorSize_ = 4096;
    std::vector<Hash> hashes_;
    std::vector<Block> blocks_;
};

// Several archives searched in order (a patch first, then the expansion, then the classic data), as the game does.
class MpqSet {
public:
    void add(std::unique_ptr<MpqArchive> a) { if (a) archives_.push_back(std::move(a)); }
    bool read(const std::string& name, std::vector<uint8_t>* out) const;
    bool empty() const { return archives_.empty(); }

private:
    std::vector<std::unique_ptr<MpqArchive>> archives_;
};

// A DC6 sprite: frames of palette indices (0 transparent), each with its size and offset.
struct Dc6Frame {
    int width = 0, height = 0, offsetX = 0, offsetY = 0;
    std::vector<uint8_t> pixels;  // width * height, 0 = transparent
};
struct Dc6 {
    int directions = 0, framesPerDirection = 0;
    std::vector<Dc6Frame> frames;  // direction-major
};
bool parseDc6(const std::vector<uint8_t>& data, Dc6* out);

using Palette256 = std::array<Rgb, 256>;
// A Diablo II palette (pal.dat: 256 entries of blue, green, red).
bool parseD2Palette(const std::vector<uint8_t>& data, Palette256* out);

// Draws a DC6 frame into an image with its top-left at (x, y); `rows` limits it to the bottom `rows` lines (the globes),
// `colour` tints it (255 keeps it) and `alpha` (out of 256) blends it.
void drawDc6(Image& img, const Dc6Frame& f, const Palette256& pal, int x, int y, int rows = -1, int alpha = 256);

// Diablo II's bitmap fonts (font16.dc6 with its .tbl): glyphs by character code, drawn in a colour.
struct D2Font {
    Dc6 glyphs;
    std::vector<int> advance;  // per character code
    int height = 16;
    bool load(const MpqSet& mpq, const std::string& name);  // e.g. "data\\local\\font\\latin\\font16"
    int width(const std::string& s) const;
    void draw(Image& img, int x, int y, const std::string& s, Rgb colour, const Palette256& pal) const;
};

}  // namespace canaveral
