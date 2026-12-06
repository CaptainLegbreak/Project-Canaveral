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

// Draws one <zar> image with a palette into `out` at the image's point (opaque runs replace, alpha runs blend).
void drawZar(RgbaImage& out, const ZarImage& img, const std::vector<Rgba>& palette);

// A Tactics map tile (.til in tiles_0.bos): a box in the world (x across, y up, z deep, in Tactics' units), the art
// drawn for it (one frame, or several for an animated tile), what it is (wall, floor, object, stairs, roof) and
// whether it can be seen through. Its art sits on screen relative to worldToScreen of the box's corner.
enum class TacticsTileType { Wall, Floor, Object, Stairs, Roof, Unknown };
struct TacticsTile {
    std::string name;
    int sizeX = 0, sizeY = 0, sizeZ = 0;
    int offsetX = 0, offsetY = 0;  // where the art starts relative to the box's corner on screen
    TacticsTileType type = TacticsTileType::Unknown;
    int material = 0;
    bool seeThrough = false, invisible = false;
    struct Frame {
        ZarImage image;
        int x = 0, y = 0;
    };
    std::vector<Frame> frames;
    std::vector<Rgba> palette;
};
bool parseTacticsTile(const std::vector<uint8_t>& data, const std::string& name, TacticsTile* out,
                      std::string* error = nullptr);
// A tile's frame as an image whose left/top are its place relative to worldToScreen(the box's corner).
RgbaImage drawTacticsTile(const TacticsTile& t, int frame = 0);
// Tactics' projection: 6 pixels across and 3 down per unit of x, the opposite across for z, 7 up per unit of height.
inline void tacticsWorldToScreen(int x, int y, int z, int* sx, int* sy) {
    *sx = 6 * (x - z);
    *sy = 3 * (x + z) - 7 * y;
}

// A Tactics map (a mission's .mis: "<world>", then gzip data holding its <mapManager>): the tiles it uses (by path
// inside tiles_0.bos) and every placed tile with its box, moved so the map's corner is at 0, 0, 0 (adapted from
// FreeFT's converter).
struct TacticsBox {
    int x = 0, y = 0, z = 0, ex = 0, ey = 0, ez = 0;  // min and max corners
};
struct TacticsMap {
    std::vector<std::string> tiles;  // "tiles/....til"
    struct Placed {
        int tile = 0;
        TacticsBox box;
    };
    std::vector<Placed> placed;
    int sizeX = 0, sizeY = 0, sizeZ = 0;
};
bool parseTacticsMap(const std::vector<uint8_t>& data, TacticsMap* out, std::string* error = nullptr);

// Which of two boxes is drawn first in Tactics' projection (FreeFT's rule): -2 or -1 when `a` goes first, 2 or 1 when
// `b` does (2 for certain, 1 when only height decides), 0 when they can't be told apart.
int tacticsDrawingOrder(const TacticsBox& a, const TacticsBox& b);

// Draws a scene of boxed pictures into `out` (its left/top: the view's corner on screen) in Tactics' order: the screen is
// cut into 128-pixel squares and each square's pictures are sorted by their boxes (FreeFT's scene renderer), so a
// cycle can only spoil one square. Each picture's left/top are on screen.
constexpr uint8_t kTacticsFaded = 96;  // a cut-away wall's alpha (tacticsCutaway)
struct TacticsSceneItem {
    TacticsBox box;
    const RgbaImage* image = nullptr;
    int x = 0, y = 0;  // where the picture's corner goes on screen
    uint8_t alpha = 255;  // 0: not drawn (cut away); less than 255: faded
    bool inHole = false;  // faded only inside the see-through circle (when there is one), fully at its middle
};
// Diablo II's see-through circle: when given, faded pictures (alpha kTacticsFaded) fade only inside a circle round
// the player on screen, fully at its middle and not at all at its edge, so a wall in front opens a soft window rather
// than vanishing whole.
struct TacticsSeeThrough {
    int x = 0, y = 0;  // the circle's middle on screen
    int radius = 60;
};
void drawTacticsScene(RgbaImage& out, const std::vector<TacticsSceneItem>& items, const TacticsSeeThrough* hole = nullptr);

// The cutaway, after FreeFT's occluders (occluder_map.cpp), made automatic for Tactics' maps:
//  - Roofs: each roof and whatever stands on it or above it (tiles touching it from its height up) is one occluder,
//    found by flooding out from every roof tile. Standing under one hides it, and every occluder above a hidden one
//    (upper floors) goes with it, so the player sees into the building.
//  - Walls: a wall or tall object in front of the player (drawn after them) that covers them on screen and rises above
//    their middle is faded, so the player is never lost behind a wall.
struct TacticsOccluders {
    std::vector<int> of;                     // per placed tile: its occluder, or -1
    std::vector<std::vector<int>> members;   // per occluder: its placed tiles
    std::vector<TacticsBox> bounds;          // per occluder: the box around them
};
TacticsOccluders buildTacticsOccluders(const TacticsMap& map, const std::vector<TacticsTileType>& tileTypes);
// Fades the cutaway in and out instead of all at once: each tile's alpha moves toward its target (tacticsCutaway's)
// at a full fade per `fadeSeconds`, and a wall fading back in keeps the see-through circle until it is whole again.
struct TacticsFader {
    std::vector<float> alpha;
    std::vector<bool> inHole;
    void step(const std::vector<uint8_t>& target, float seconds, float fadeSeconds = 0.3f);
    uint8_t at(size_t i) const { return i < alpha.size() ? uint8_t(alpha[i] + 0.5f) : 255; }
};
// The alpha for each placed tile with the player in `spectator` (255 shown, 0 cut away, kTacticsFaded faded).
std::vector<uint8_t> tacticsCutaway(const TacticsMap& map, const std::vector<TacticsTileType>& tileTypes,
                                    const TacticsOccluders& occluders, const TacticsBox& spectator);

}  // namespace canaveral
