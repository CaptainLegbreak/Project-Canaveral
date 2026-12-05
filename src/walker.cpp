#include "walker.h"

namespace canaveral {

ScreenPos hexStepOnScreen(HexDir d) {
    static const ScreenPos kStep[kHexDirCount] = {{16, -12}, {32, 0}, {16, 12}, {-16, 12}, {-32, 0}, {-16, -12}};
    return kStep[static_cast<int>(d)];
}

void Walker::setRoute(const std::vector<HexDir>& route) {
    route_ = route;
    step_ = 0;
    frame_ = 0;
    offX_ = offY_ = 0;
    if (!route_.empty()) facing_ = route_[0];
}

bool Walker::advance(const Frm& walk) {
    if (!walking()) return false;
    const auto& frames = walk.directions[static_cast<int>(facing_)];
    if (frames.empty()) return false;
    frame_ = (frame_ + 1) % int(frames.size());
    offX_ += frames[frame_].offsetX;
    offY_ += frames[frame_].offsetY;
    const ScreenPos d = hexStepOnScreen(facing_);
    const bool reached = (d.x > 0 && d.x <= offX_) || (d.x < 0 && d.x >= offX_) || (d.y > 0 && d.y <= offY_) ||
                         (d.y < 0 && d.y >= offY_);
    if (!reached) return false;
    const HexPos next = grid_.neighbor(pos_, facing_);
    if (!grid_.contains(next)) {
        step_ = route_.size();
        return false;
    }
    pos_ = next;
    offX_ -= d.x;
    offY_ -= d.y;
    ++step_;
    // Turning keeps the animation's frame and what's left of the offset, as Fallout does.
    if (walking()) facing_ = route_[step_];
    if (!walking()) {
        frame_ = 0;
        offX_ = offY_ = 0;
    }
    return true;
}

}  // namespace canaveral
