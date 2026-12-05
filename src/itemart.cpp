#include "itemart.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "ziparchive.h"

namespace canaveral {

FrmFrame toFalloutArt(const RgbaImage& img, const std::array<Rgb, 256>& palette, int maxW, int maxH) {
    FrmFrame out;
    if (img.width <= 0 || img.height <= 0) return out;
    // The visible part.
    int x0 = img.width, y0 = img.height, x1 = -1, y1 = -1;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (img.pixels[size_t(y) * img.width + x].a >= 32) {
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            }
    if (x1 < 0) return out;
    const int cw = x1 - x0 + 1, ch = y1 - y0 + 1;
    const double scale = std::min({1.0, double(maxW) / cw, double(maxH) / ch});
    const int w = std::max(1, int(std::lround(cw * scale))), h = std::max(1, int(std::lround(ch * scale)));
    // Area averaging, colour weighted by coverage.
    struct Acc {
        double r = 0, g = 0, b = 0, a = 0, n = 0;
    };
    std::vector<Acc> acc(size_t(w) * h);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            const Rgba p = img.pixels[size_t(y0 + y) * img.width + (x0 + x)];
            Acc& a = acc[size_t(std::min(h - 1, int(y * scale))) * w + std::min(w - 1, int(x * scale))];
            const double al = p.a / 255.0;
            a.r += p.r * al, a.g += p.g * al, a.b += p.b * al, a.a += al, a.n += 1;
        }
    auto animated = [](int i) { return i >= 229 && i <= 254; };
    auto nearest = [&](double r, double g, double b) {
        int best = 1;
        double bestD = 1e300;
        for (int j = 1; j < 256; ++j) {
            if (animated(j)) continue;
            const Rgb& p = palette[size_t(j)];
            const double dr = p.r - r, dg = p.g - g, db = p.b - b;
            const double d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
            if (d < bestD) bestD = d, best = j;
        }
        return best;
    };
    out.width = w;
    out.height = h;
    out.pixels.assign(size_t(w) * h, 0);
    // Floyd-Steinberg over the kept pixels only.
    std::vector<std::array<double, 3>> err(size_t(w) * h, {0, 0, 0});
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const Acc& a = acc[size_t(y) * w + x];
            if (a.n == 0 || a.a / a.n < 0.5) continue;
            const auto& e = err[size_t(y) * w + x];
            const double r = std::clamp(a.r / a.a + e[0], 0.0, 255.0), g = std::clamp(a.g / a.a + e[1], 0.0, 255.0),
                         b = std::clamp(a.b / a.a + e[2], 0.0, 255.0);
            const int k = nearest(r, g, b);
            out.pixels[size_t(y) * w + x] = uint8_t(k);
            const double er = r - palette[size_t(k)].r, eg = g - palette[size_t(k)].g, eb = b - palette[size_t(k)].b;
            auto spread = [&](int dx, int dy, double f) {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || nx >= w || ny >= h) return;
                auto& t = err[size_t(ny) * w + nx];
                t[0] += er * f, t[1] += eg * f, t[2] += eb * f;
            };
            spread(1, 0, 7 / 16.0), spread(-1, 1, 3 / 16.0), spread(0, 1, 5 / 16.0), spread(1, 1, 1 / 16.0);
        }
    return out;
}

RgbaImage tacticsItemPicture(ZipArchive& archive, const std::string& spritePath) {
    std::vector<uint8_t> b;
    TacticsSprite s;
    if (!archive.read(spritePath, &b) || !parseTacticsSprite(b, &s)) return {};
    int si = s.findSequence("guibig");
    if (si < 0) si = s.findSequence("guismall");
    if (si < 0) return {};
    const TacticsSequence& q = s.sequences[size_t(si)];
    if (q.collection < 0 || size_t(q.collection) >= s.collections.size()) return {};
    const TacticsCollection& c = s.collections[size_t(q.collection)];
    for (int f : q.frames)
        if (f >= 0 && f < c.frameCount) return composeTacticsFrame(c, f, 0);
    return {};
}

}  // namespace canaveral
