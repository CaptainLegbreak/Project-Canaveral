// Reads every Tactics sprite (.spr) in a .bos archive and reports any that don't parse or compose; optionally draws
// one sprite's first sequence in all its directions to a PPM sheet (on grey, alpha blended).
// Usage: tactics_check <file.bos> [<sprite path inside> <out.ppm> [sequence name]]
#include "../src/tactics.h"
#include "../src/ziparchive.h"

#include <cstdio>
#include <string>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::string err;
    auto zip = ZipArchive::open(argv[1], &err);
    if (!zip) {
        std::printf("%s: %s\n", argv[1], err.c_str());
        return 1;
    }
    int sprites = 0, bad = 0;
    long frames = 0;
    for (const std::string& name : zip->names()) {
        if (name.size() < 4 || name.compare(name.size() - 4, 4, ".spr") != 0) continue;
        ++sprites;
        std::vector<uint8_t> b;
        TacticsSprite s;
        if (!zip->read(name, &b) || !parseTacticsSprite(b, &s, &err)) {
            if (++bad <= 5) std::printf("  %s: %s\n", name.c_str(), err.c_str());
            continue;
        }
        for (const TacticsCollection& c : s.collections)
            for (int f = 0; f < c.frameCount; ++f)
                for (int d = 0; d < c.dirCount; ++d) {
                    composeTacticsFrame(c, f, d);
                    ++frames;
                }
    }
    std::printf("%s: %d sprites, %d that don't read, %ld frames composed\n", argv[1], sprites, bad, frames);
    if (argc < 4) return bad ? 1 : 0;

    std::vector<uint8_t> b;
    TacticsSprite s;
    if (!zip->read(argv[2], &b) || !parseTacticsSprite(b, &s, &err)) {
        std::printf("cannot read %s: %s\n", argv[2], err.c_str());
        return 1;
    }
    for (const TacticsSequence& q : s.sequences) std::printf("  sequence %s (%zu frames, collection %d)\n", q.name.c_str(), q.frames.size(), q.collection);
    int si = argc > 4 ? s.findSequence(argv[4]) : 0;
    if (si < 0) si = 0;
    const TacticsSequence& seq = s.sequences[size_t(si)];
    const TacticsCollection& c = s.collections[size_t(seq.collection)];
    int frame = 0;
    for (int f : seq.frames)
        if (f >= 0) {
            frame = f;
            break;
        }
    // One cell per direction.
    int cellW = 0, cellH = 0;
    std::vector<RgbaImage> imgs;
    for (int d = 0; d < c.dirCount; ++d) {
        imgs.push_back(composeTacticsFrame(c, std::min(frame, c.frameCount - 1), d));
        cellW = std::max(cellW, imgs.back().width);
        cellH = std::max(cellH, imgs.back().height);
    }
    const int W = cellW * int(imgs.size()), H = cellH;
    std::vector<uint8_t> rgb(size_t(W) * H * 3, 96);
    for (size_t d = 0; d < imgs.size(); ++d)
        for (int y = 0; y < imgs[d].height; ++y)
            for (int x = 0; x < imgs[d].width; ++x) {
                const Rgba p = imgs[d].pixels[size_t(y) * imgs[d].width + x];
                uint8_t* o = &rgb[(size_t(y) * W + int(d) * cellW + x) * 3];
                o[0] = uint8_t((p.r * p.a + o[0] * (255 - p.a)) / 255);
                o[1] = uint8_t((p.g * p.a + o[1] * (255 - p.a)) / 255);
                o[2] = uint8_t((p.b * p.a + o[2] * (255 - p.a)) / 255);
            }
    std::FILE* f = std::fopen(argv[3], "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    std::printf("drew %s, sequence %s frame %d, %d directions\n", argv[2], seq.name.c_str(), frame, c.dirCount);
    return 0;
}
