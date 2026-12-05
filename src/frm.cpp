#include "frm.h"

#include <algorithm>

namespace canaveral {

namespace {

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint16_t be16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
int16_t sbe16(const uint8_t* p) { return int16_t(be16(p)); }

constexpr size_t kHeaderSize = 62;
constexpr size_t kFrameHeaderSize = 12;

}  // namespace

bool parseFrm(const std::vector<uint8_t>& data, Frm* out) {
    if (data.size() < kHeaderSize) return false;
    const uint8_t* d = data.data();
    Frm frm;
    frm.fps = be16(d + 4);
    frm.actionFrame = be16(d + 6);
    frm.framesPerDirection = be16(d + 8);
    if (frm.framesPerDirection <= 0) return false;
    std::array<uint32_t, 6> offsets{};
    for (int i = 0; i < 6; ++i) {
        frm.shiftX[i] = sbe16(d + 10 + 2 * i);
        frm.shiftY[i] = sbe16(d + 22 + 2 * i);
        offsets[i] = be32(d + 34 + 4 * i);
    }
    for (int dir = 0; dir < 6; ++dir) {
        // Directions that share another's data point at the same offset.
        int same = -1;
        for (int prev = 0; prev < dir; ++prev)
            if (offsets[prev] == offsets[dir]) same = prev;
        if (same >= 0) {
            frm.directions[dir] = frm.directions[same];
            continue;
        }
        size_t p = kHeaderSize + offsets[dir];
        for (int f = 0; f < frm.framesPerDirection; ++f) {
            if (p + kFrameHeaderSize > data.size()) return false;
            FrmFrame frame;
            frame.width = be16(d + p);
            frame.height = be16(d + p + 2);
            const uint32_t size = be32(d + p + 4);
            frame.offsetX = sbe16(d + p + 8);
            frame.offsetY = sbe16(d + p + 10);
            const size_t pixels = size_t(frame.width) * size_t(frame.height);
            if (size != pixels || p + kFrameHeaderSize + pixels > data.size()) return false;
            frame.pixels.assign(d + p + kFrameHeaderSize, d + p + kFrameHeaderSize + pixels);
            frm.directions[dir].push_back(std::move(frame));
            p += kFrameHeaderSize + pixels;
        }
    }
    *out = std::move(frm);
    return true;
}

bool parsePalette(const std::vector<uint8_t>& data, std::array<Rgb, 256>* out) {
    if (data.size() < 768) return false;
    for (int i = 0; i < 256; ++i) {
        (*out)[i].r = uint8_t(std::min(255, data[3 * i] * 4));
        (*out)[i].g = uint8_t(std::min(255, data[3 * i + 1] * 4));
        (*out)[i].b = uint8_t(std::min(255, data[3 * i + 2] * 4));
    }
    return true;
}

}  // namespace canaveral
