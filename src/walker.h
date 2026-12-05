// A critter walking (or running) hex to hex the way Fallout moves it: each frame of the walk animation adds that
// frame's offset to the critter's offset from its hex; once the offset reaches the next hex's screen distance in
// either axis, the critter moves onto that hex and the distance is taken off its offset. So the animation's own
// frame offsets set the walking speed, and the feet stay planted.
#pragma once

#include <cstddef>
#include <vector>

#include "frm.h"
#include "hexgrid.h"

namespace canaveral {

// Screen distance from a hex's centre to its neighbour's, per direction (the same for every hex).
ScreenPos hexStepOnScreen(HexDir d);

class Walker {
public:
    Walker(const HexGrid& grid, HexPos start, HexDir facing) : grid_(grid), pos_(start), facing_(facing) {}

    // Queue a route: the direction of each hex step.
    void setRoute(const std::vector<HexDir>& route);
    bool walking() const { return step_ < route_.size(); }

    // Advance one frame of the walk animation; returns true if the critter entered a new hex this frame.
    bool advance(const Frm& walk);

    HexPos pos() const { return pos_; }
    HexDir facing() const { return facing_; }
    int frame() const { return frame_; }
    int offsetX() const { return offX_; }
    int offsetY() const { return offY_; }

private:
    const HexGrid& grid_;
    HexPos pos_;
    HexDir facing_;
    std::vector<HexDir> route_;
    size_t step_ = 0;
    int frame_ = 0;
    int offX_ = 0, offY_ = 0;
};

}  // namespace canaveral
