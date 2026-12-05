// Fallout Tactics' item pictures beside the same pictures turned into Fallout 2 inventory art (itemart.h), to judge
// them against Fallout 2's own icons: each row shows the Tactics picture, then the converted one at Fallout 2's size.
// Usage: tactics_items <Fallout 2 folder> <Tactics core folder> <out.ppm> [sprite path inside spr-sprites_0.bos ...]
// (without paths: the accessories Fallout 2 lacks: the Brotherhood bracelets, the gloves, the night vision goggles)
#include "../src/dat.h"
#include "../src/font.h"
#include "../src/frm.h"
#include "../src/itemart.h"
#include "../src/maprender.h"
#include "../src/ziparchive.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = DatArchive::open(std::string(argv[1]) + "/master.dat");
    if (!master) master = DatArchive::open(std::string(argv[1]) + "/MASTER.DAT");
    std::string err;
    auto zip = ZipArchive::open(std::string(argv[2]) + "/spr-sprites_0.bos", &err);
    if (!master || !zip) return 1;
    std::vector<uint8_t> b;
    std::array<Rgb, 256> pal{};
    if (master->read("COLOR.PAL", &b)) parsePalette(b, &pal);
    Font font;
    if (!master->read("FONT1.FON", &b) || !parseFon(b, &font)) return 1;
    std::vector<std::string> paths;
    for (int i = 4; i < argc; ++i) paths.push_back(argv[i]);
    if (paths.empty())
        for (const char* p : {"items/keys/BOS Bracelet Blue", "items/keys/BOS Bracelet Red", "items/keys/BOS Bracelet White",
                              "weapons/Unarmed/Razor Glove", "weapons/Unarmed/Sap Glove", "weapons/Unarmed/Mace Glove",
                              "weapons/Unarmed/Knuckleduster", "items/Useful Objects/Rubber Boots",
                              "items/Skill Enhancers/Stealth Boy", "weapons/Rifles/AK-47", "weapons/Pistols/Desert Eagle"})
            paths.push_back(std::string("sprites/") + p + ".spr");
    const int rowH = 80, W = 420;
    Image img;
    img.width = W;
    img.height = rowH * int(paths.size());
    img.rgb.assign(size_t(img.width) * img.height * 3, 0);
    for (size_t k = 0; k < paths.size(); ++k) {
        const int y0 = int(k) * rowH;
        for (int y = y0 + 1; y < y0 + rowH - 1; ++y)
            for (int x = 0; x < W; ++x) {
                uint8_t* o = &img.rgb[(size_t(y) * W + x) * 3];
                o[0] = 20, o[1] = 18, o[2] = 14;
            }
        const RgbaImage pic = tacticsItemPicture(*zip, paths[k]);
        if (pic.width == 0) {
            std::printf("%s: no picture\n", paths[k].c_str());
            continue;
        }
        // The Tactics picture, alpha-blended.
        for (int y = 0; y < pic.height && y < rowH - 4; ++y)
            for (int x = 0; x < pic.width && x < 180; ++x) {
                const Rgba p = pic.pixels[size_t(y) * pic.width + x];
                uint8_t* o = &img.rgb[(size_t(y0 + 2 + y) * W + 4 + x) * 3];
                o[0] = uint8_t((p.r * p.a + o[0] * (255 - p.a)) / 255);
                o[1] = uint8_t((p.g * p.a + o[1] * (255 - p.a)) / 255);
                o[2] = uint8_t((p.b * p.a + o[2] * (255 - p.a)) / 255);
            }
        // Converted, at the size of Fallout 2's larger inventory icons.
        const FrmFrame fr = toFalloutArt(pic, pal, 90, 60);
        for (int y = 0; y < fr.height; ++y)
            for (int x = 0; x < fr.width; ++x) {
                const uint8_t i = fr.pixels[size_t(y) * fr.width + x];
                if (!i) continue;
                uint8_t* o = &img.rgb[(size_t(y0 + 4 + y) * W + 196 + x) * 3];
                o[0] = pal[i].r, o[1] = pal[i].g, o[2] = pal[i].b;
            }
        std::string name = paths[k].substr(paths[k].rfind('/') + 1);
        name = name.substr(0, name.size() - 4);
        font.draw(img, 296, y0 + 6, name, {200, 180, 120});
        font.draw(img, 296, y0 + 6 + font.height + 2, std::to_string(pic.width) + "x" + std::to_string(pic.height) + " -> " +
                                                     std::to_string(fr.width) + "x" + std::to_string(fr.height),
                  {150, 150, 150});
        std::printf("%s: %dx%d -> %dx%d\n", name.c_str(), pic.width, pic.height, fr.width, fr.height);
    }
    writePpm(img, argv[3]);
    return 0;
}
