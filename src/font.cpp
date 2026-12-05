#include "font.h"

namespace canaveral {

namespace {

int32_t le32(const std::vector<uint8_t>& d, size_t p) {
    return int32_t(uint32_t(d[p]) | (uint32_t(d[p + 1]) << 8) | (uint32_t(d[p + 2]) << 16) | (uint32_t(d[p + 3]) << 24));
}

}  // namespace

bool parseFon(const std::vector<uint8_t>& d, Font* out) {
    // Glyph count, height, spacing, two unused words, then a width and data offset per glyph, then the bitmaps.
    if (d.size() < 20) return false;
    const int count = le32(d, 0);
    Font f;
    f.height = le32(d, 4);
    f.spacing = le32(d, 8);
    if (count <= 0 || count > 256 || f.height <= 0 || f.height > 64) return false;
    const size_t table = 20, data = table + size_t(count) * 8;
    if (d.size() < data) return false;
    for (int i = 0; i < count; ++i) f.glyphs.push_back({le32(d, table + i * 8), le32(d, table + i * 8 + 4)});
    f.bits.assign(d.begin() + data, d.end());
    for (const FonGlyph& g : f.glyphs)
        if (g.width < 0 || g.width > 64 || size_t(g.offset) + size_t((g.width + 7) / 8) * f.height > f.bits.size())
            return false;
    *out = std::move(f);
    return true;
}

int Font::textWidth(const std::string& s) const {
    int w = 0;
    for (unsigned char c : s)
        if (c < glyphs.size()) w += glyphs[c].width + spacing;
    return w;
}

void Font::draw(Image& img, int x, int y, const std::string& s, Rgb color, Rgb outline) const {
    auto plot = [&](int px, int py, Rgb c) {
        if (px < 0 || py < 0 || px >= img.width || py >= img.height) return;
        uint8_t* o = &img.rgb[(size_t(py) * img.width + px) * 3];
        o[0] = c.r;
        o[1] = c.g;
        o[2] = c.b;
    };
    auto glyphs_at = [&](int ox, int oy, Rgb c) {
        int cx = ox;
        for (unsigned char ch : s) {
            if (ch >= glyphs.size()) continue;
            const FonGlyph& g = glyphs[ch];
            const int stride = (g.width + 7) / 8;
            for (int row = 0; row < height; ++row)
                for (int col = 0; col < g.width; ++col)
                    if (bits[size_t(g.offset) + size_t(row) * stride + col / 8] & (0x80 >> (col % 8))) plot(cx + col, oy + row, c);
            cx += g.width + spacing;
        }
    };
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) glyphs_at(x + dx, y + dy, outline);
    glyphs_at(x, y, color);
}

}  // namespace canaveral
