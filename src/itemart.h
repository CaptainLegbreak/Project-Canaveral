// Fallout Tactics' item pictures as Fallout 2 inventory art. Tactics draws its items at a higher resolution with soft
// edges (each item sprite has a "guibig" and a "guismall" picture besides the one on the ground); Fallout 2's are
// smaller, hard-edged and in its 256-colour palette. Converting one: cut to the visible part, scale down by averaging
// (never up), keep the pixels at least half covered, and put each in Fallout's palette with error diffusion so
// gradients keep their shading. Transparent (0) and Fallout's animated colours are never used. The pictures are read
// from the player's own Tactics install when needed; nothing is stored.
#pragma once

#include <array>
#include <string>

#include "frm.h"
#include "tactics.h"

namespace canaveral {

class ZipArchive;

// Converts an RGBA picture to a Fallout frame no larger than maxW x maxH (aspect kept).
FrmFrame toFalloutArt(const RgbaImage& img, const std::array<Rgb, 256>& palette, int maxW, int maxH);

// A Tactics item's inventory picture ("guibig") from a sprite archive (spr-sprites_0.bos), e.g.
// "sprites/items/keys/BOS Bracelet Blue.spr"; empty when it isn't there.
RgbaImage tacticsItemPicture(ZipArchive& archive, const std::string& spritePath);

}  // namespace canaveral
