// Draws Diablo II UI sprites (DC6) from the player's install into images, every frame side by side, to check the
// archive reader (mpq.h) and to see what each panel holds.
// Usage: d2ui_dump <Diablo II folder> <out dir> <dc6 path>...
#include "../src/mpq.h"

#include <cstdio>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    MpqSet mpq;
    for (const char* n : {"Patch_D2.mpq", "d2exp.mpq", "d2data.mpq"}) mpq.add(MpqArchive::open(std::string(argv[1]) + "/" + n));
    std::vector<uint8_t> b;
    Palette256 pal{};
    if (!mpq.read("data\\global\\palette\\ACT1\\pal.dat", &b) || !parseD2Palette(b, &pal)) {
        std::printf("no palette\n");
        return 1;
    }
    for (int i = 3; i < argc; ++i) {
        Dc6 d;
        if (!mpq.read(argv[i], &b) || !parseDc6(b, &d)) {
            std::printf("%s: missing\n", argv[i]);
            continue;
        }
        int w = 0, h = 0;
        for (const Dc6Frame& f : d.frames) w += f.width + 4, h = std::max(h, f.height);
        Image img;
        img.width = std::max(1, w), img.height = std::max(1, h);
        img.rgb.assign(size_t(img.width * img.height * 3), 40);
        int x = 0;
        std::printf("%s: %d dirs x %d frames:", argv[i], d.directions, d.framesPerDirection);
        for (const Dc6Frame& f : d.frames) {
            std::printf(" %dx%d", f.width, f.height);
            drawDc6(img, f, pal, x, 0);
            x += f.width + 4;
        }
        std::printf("\n");
        std::string name = argv[i];
        name = name.substr(name.find_last_of('\\') + 1);
        writePpm(img, std::string(argv[2]) + "/" + name + ".ppm");
    }
    return 0;
}
