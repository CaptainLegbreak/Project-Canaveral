// Draws a Fallout map elevation to an RGB image: floors, then objects (flat ones first, then by hex), then roofs.
// A developer preview and the reference for the engine's renderer; critters are drawn standing, unarmed.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "dat.h"
#include "falloutmap.h"
#include "frm.h"
#include "lighting.h"
#include "mapobjects.h"

namespace canaveral {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgb;  // width * height * 3
    ScreenPos origin;          // the screen position (HexGrid frame) of pixel (0, 0)
};

struct RenderOptions {
    bool floors = true;
    bool objects = true;
    bool roofs = true;
    bool markers = false;  // editor-only markers (exit grids, scroll blockers): hidden in the game
    std::vector<bool> hiddenRoofs;  // per square (see roofs.h); empty: show every roof
    // Fallout's see-through "egg": walls and scenery between the camera and the player at this tile fade inside an
    // egg-shaped area around him. -1: off.
    int eggTile = -1;
    ProtoKinds* protos = nullptr;  // needed for the egg (walls' and scenery's extended flags)
    // A game-sized view: when width and height are set, only this screen rectangle (HexGrid frame) is drawn, into an
    // image of exactly that size, as the game draws its window. Otherwise the whole elevation is drawn.
    // Lighting (lighting.h): objects take their hex's level, floors the level of the hex under each pixel, roofs the
    // ambient. Null: everything at full light.
    const LightMap* light = nullptr;
    struct View {
        int x = 0, y = 0, width = 0, height = 0;
    } view;
};

// The view of a given size with a hex's centre in its middle, as the game centres its window on the player.
RenderOptions::View viewCenteredOn(int tile, int width, int height);

// The two letters of a critter's art file for an animation (Fallout's numbering: 0 stand, 1 walk, 14 hit from the
// front, 16 punch, 18 throw, 20 fall back, 45 fire single, ...) holding a weapon (0 none, 5 pistol, 7 rifle, ...).
// Empty when there is no such art (weapon moves with no weapon).
std::string critterAnimationCode(int anim, int weapon);

// Fallout's tests of where one hex lies relative to another on screen.
bool tileInFrontOf(int tile1, int tile2);
bool tileToRightOf(int tile1, int tile2);

class MapRenderer {
public:
    // dat: the game's master.dat; critters: its critter.dat (may be the same archive or null to skip critters).
    MapRenderer(DatArchive* master, DatArchive* critters);

    Image render(const FalloutMap& map, const MapContents& contents, int elevation, const RenderOptions& opt);

    // An object's art by its art id (critters: their animation and weapon from the id's upper bits); null if missing.
    const Frm* objectArt(int32_t fid);
    // Critters (by critters.lst index) drawn with their alias's art for moves they have no art for, as Fallout draws
    // the player (the tribal Chosen One with a rifle wears the jumpsuit art). Others keep their own art: an NPC given
    // a weapon it can't hold is drawn empty-handed rather than turned into the Vault Dweller.
    void useAliasArtFor(int critterIndex) { aliased_.push_back(critterIndex); }

    // How many objects had no art the renderer could find, after the last render.
    int missingArt() const { return missing_; }
    // The art ids of the objects the last render could not draw.
    const std::vector<int32_t>& missingFids() const { return missingFids_; }
    // How many critters' animations had no art and were drawn standing instead, after the last render.
    int animationFallbacks() const { return fallbacks_; }

private:
    struct Sprite {
        ScreenPos pos;  // top-left
        const FrmFrame* frame;
        bool egg = false;  // drawn through the egg mask
        int light = 65536;  // 0..65536
        bool floor = false;  // lit per pixel from the hex under it
    };
    const Frm* tileArt(int id);
    const Frm* load(DatArchive* dat, const std::string& path);

    DatArchive* master_;
    DatArchive* critters_;
    std::array<Rgb, 256> palette_{};
    std::vector<std::string> tiles_;
    std::array<std::vector<std::string>, 6> lists_;  // items, critters, scenery, walls, tiles, misc
    std::vector<std::string> intrface_;
    std::map<std::string, Frm> cache_;
    std::map<std::string, bool> failed_;
    int missing_ = 0;
    std::vector<int32_t> missingFids_;
    std::vector<int> aliased_;
    int fallbacks_ = 0;
};

// Writes a binary PPM (P6).
bool writePpm(const Image& img, const std::string& path);

}  // namespace canaveral
