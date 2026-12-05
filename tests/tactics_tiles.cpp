// Reads every Fallout Tactics map tile (.til) in tiles_0.bos and reports any that don't read, with counts by kind;
// optionally draws the tiles whose path contains a word as a contact sheet (on grey, alpha blended).
// Usage: tactics_tiles <tiles_0.bos> [<word in the path> <out.ppm> [how many, default 60]]
#include "../src/tactics.h"
#include "../src/ziparchive.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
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
    std::string word = argc > 3 ? argv[2] : "";  // matched without case (the archive's names are lower-cased)
    for (char& c : word) c = char(std::tolower(static_cast<unsigned char>(c)));
    const int want = argc > 4 ? std::atoi(argv[4]) : 60;
    static const char* kKinds[] = {"wall", "floor", "object", "stairs", "roof", "unknown"};
    std::map<std::string, int> kinds;
    int tiles = 0, bad = 0, seeThrough = 0, animated = 0, invisible = 0;
    std::vector<std::pair<std::string, RgbaImage>> sheet;
    for (const std::string& name : zip->names()) {
        if (name.size() < 4 || name.compare(name.size() - 4, 4, ".til") != 0) continue;
        ++tiles;
        std::vector<uint8_t> b;
        TacticsTile t;
        if (!zip->read(name, &b) || !parseTacticsTile(b, name, &t, &err)) {
            if (++bad <= 5) std::printf("  %s: %s\n", name.c_str(), err.c_str());
            continue;
        }
        ++kinds[kKinds[int(t.type)]];
        seeThrough += t.seeThrough;
        animated += t.frames.size() > 1;
        invisible += t.invisible;
        if (!word.empty() && int(sheet.size()) < want && name.find(word) != std::string::npos)
            sheet.push_back({name, drawTacticsTile(t)});
    }
    std::printf("%s: %d tiles, %d that don't read; %d see-through, %d animated, %d invisible;", argv[1], tiles, bad, seeThrough, animated, invisible);
    for (const auto& [k, n] : kinds) std::printf(" %s %d", k.c_str(), n);
    std::printf("\n");
    if (word.empty()) return bad ? 1 : 0;
    // A sheet: cells as large as the largest tile, ten across.
    int cw = 1, ch = 1;
    for (const auto& [n, img] : sheet) cw = std::max(cw, img.width + 4), ch = std::max(ch, img.height + 4);
    const int cols = 10, rows = std::max(1, (int(sheet.size()) + cols - 1) / cols);
    const int W = cw * cols, H = ch * rows;
    std::vector<uint8_t> rgb(size_t(W) * H * 3, 96);
    for (size_t k = 0; k < sheet.size(); ++k) {
        const RgbaImage& img = sheet[k].second;
        const int ox = int(k % cols) * cw + 2, oy = int(k / cols) * ch + 2;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                const Rgba p = img.pixels[size_t(y) * img.width + x];
                uint8_t* o = &rgb[(size_t(oy + y) * W + ox + x) * 3];
                o[0] = uint8_t((p.r * p.a + o[0] * (255 - p.a)) / 255);
                o[1] = uint8_t((p.g * p.a + o[1] * (255 - p.a)) / 255);
                o[2] = uint8_t((p.b * p.a + o[2] * (255 - p.a)) / 255);
            }
        std::printf("  %s\n", sheet[k].first.c_str());
    }
    std::FILE* f = std::fopen(argv[3], "wb");
    if (!f) return 1;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return bad ? 1 : 0;
}
