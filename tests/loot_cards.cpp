// Draws Diablo II style item cards for rolled drops: each piece's Fallout 2 inventory icon, its name in its quality's
// colour, its base, item level and properties. A look at what drops, with the art that will show in the game.
// Usage: loot_cards <Fallout 2 folder> <out.ppm> [item level, default 15] [seed] [count, default 12]
//        [kind: any | weapon | armor | accessory | unique | bases (every accessory base's icon) | uniques (all, base icon over the unique's finish)]
//        [Fallout Tactics core folder, for Canaveral's own items' pictures]
#include "../src/falloutmap.h"
#include "../src/font.h"
#include "../src/frm.h"
#include "../src/itemart.h"
#include "../src/itemlook.h"
#include "../src/ziparchive.h"
#include "../src/loot.h"
#include "../src/maprender.h"

#include <cctype>
#include <memory>
#include <cstdio>
#include <cstdlib>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    auto master = DatArchive::open(std::string(argv[1]) + "/master.dat");
    if (!master) master = DatArchive::open(std::string(argv[1]) + "/MASTER.DAT");
    if (!master) return 1;
    const int level = argc > 3 ? std::atoi(argv[3]) : 15;
    std::mt19937 rng(argc > 4 ? unsigned(std::atoi(argv[4])) : 1u);
    const int count = argc > 5 ? std::atoi(argv[5]) : 12;
    const std::string kind = argc > 6 ? argv[6] : "any";
    ItemLibrary items;
    items.load(*master);
    LootTable table;
    table.load(items);
    std::vector<uint8_t> b;
    std::array<Rgb, 256> pal{};
    if (master->read("COLOR.PAL", &b)) parsePalette(b, &pal);
    Font font;
    if (!master->read("FONT1.FON", &b) || !parseFon(b, &font)) return 1;
    // [Tactics core folder] after the kind: Canaveral's own items show their Tactics pictures (itemart.h).
    std::string zerr;
    std::unique_ptr<ZipArchive> tactics = argc > 7 ? ZipArchive::open(std::string(argv[7]) + "/spr-sprites_0.bos", &zerr) : nullptr;
    std::vector<std::string> inven;
    if (master->read("ART\\INVEN\\INVEN.LST", &b)) inven = parseList(b);
    // The pieces.
    std::vector<LootItem> pieces;
    // "bases": one card per accessory base in the install, to check their icons.
    if (kind == "bases")
        for (const ItemProto& p : items.items())
            if (const int slot = LootTable::accessorySlot(p)) {
                LootItem it;
                it.pid = p.pid;
                it.slot = slot;
                it.name = it.base = p.name;
                pieces.push_back(it);
            }
    // "uniques": every unique, its base's icon beside the icon in its finish.
    if (kind == "uniques")
        for (const UniqueItem& u : uniqueList()) {
            LootItem it = table.unique(u.name);
            if (it.pid >= 0) pieces.push_back(it);
        }
    for (int tries = 0; kind != "bases" && kind != "uniques" && int(pieces.size()) < count && tries < 100000; ++tries) {
        LootItem it;
        if (kind == "unique") {
            const auto& u = uniqueList()[std::uniform_int_distribution<size_t>(0, uniqueList().size() - 1)(rng)];
            it = table.unique(u.name);
        } else {
            const int armour = kind == "armor" ? 100 : kind == "any" ? 30 : 0;
            const int trinket = kind == "accessory" ? 100 : kind == "any" ? 25 : 0;
            it = table.roll(level, 150, rng, -1, armour, trinket);
            if (it.quality == Quality::Normal) continue;  // the cards show what is worth a look
        }
        if (it.pid >= 0) pieces.push_back(it);
    }
    // Cards in a grid, three across.
    const int cardW = 360, cardH = 170, cols = 3, rows = (int(pieces.size()) + cols - 1) / cols;
    Image img;
    img.width = cols * cardW;
    img.height = std::max(1, rows) * cardH;
    img.rgb.assign(size_t(img.width) * img.height * 3, 0);
    auto fill = [&](int x0, int y0, int w, int h, Rgb c) {
        for (int y = y0; y < y0 + h && y < img.height; ++y)
            for (int x = x0; x < x0 + w && x < img.width; ++x) {
                uint8_t* p = &img.rgb[(size_t(y) * img.width + x) * 3];
                p[0] = c.r, p[1] = c.g, p[2] = c.b;
            }
    };
    static const Rgb kColour[] = {{210, 210, 210}, {110, 110, 255}, {255, 255, 100}, {255, 160, 40}, {200, 180, 120}};
    for (size_t k = 0; k < pieces.size(); ++k) {
        const LootItem& it = pieces[k];
        const int x0 = int(k % cols) * cardW, y0 = int(k / cols) * cardH;
        fill(x0 + 2, y0 + 2, cardW - 4, cardH - 4, {20, 18, 14});
        // The inventory icon.
        const ItemProto* p = items.byPid(it.pid);
        int textX = x0 + 8;
        Frm f;
        bool art = false;
        Finish shown = finishFor(it);
        if (p && !p->picture.empty() && tactics) {
            const FrmFrame fr = toFalloutArt(tacticsItemPicture(*tactics, p->picture), pal, 90, 60);
            if (fr.width > 0) f.directions[0].push_back(fr), art = true;
        } else if (p && p->inventoryFid >= 0 && size_t(p->inventoryFid & 0xFFF) < inven.size()) {
            std::string name = inven[size_t(p->inventoryFid & 0xFFF)];
            for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
            art = master->read("ART\\INVEN\\" + name, &b) && parseFrm(b, &f) && !f.directions[0].empty();
        }
        if (p && !art) std::printf("  no picture for %s\n", p->name.c_str());
        {
            if (art) {
                const FrmFrame& fr = f.directions[0][0];
                const Finish finish = shown = visibleFinish(finishFor(it), fr, pal);
                auto icon = [&](int ix, int iy, const std::array<uint8_t, 256>& remap) {
                    for (int y = 0; y < fr.height; ++y)
                        for (int x = 0; x < fr.width; ++x) {
                            const uint8_t i = remap[fr.pixels[size_t(y) * fr.width + x]];
                            if (!i || ix + x >= img.width || iy + y >= img.height) continue;  // 0 is see-through
                            uint8_t* q = &img.rgb[(size_t(iy + y) * img.width + ix + x) * 3];
                            q[0] = pal[i].r, q[1] = pal[i].g, q[2] = pal[i].b;
                        }
                };
                const int w = std::min(fr.width, 150);
                if (kind == "uniques" && finish != Finish::None) {
                    // The base as Fallout 2 draws it, under the unique in its finish.
                    icon(x0 + 8, y0 + 8, finishRemap(Finish::None, pal));
                    icon(x0 + 8, y0 + 16 + fr.height, finishRemap(finish, pal));
                } else {
                    icon(x0 + 8, y0 + 8, finishRemap(finish, pal));
                }
                textX = x0 + 8 + w + 8;
            }
        }
        int y = y0 + 8;
        std::string title = it.name;
        while (title.size() > 4 && textX + font.textWidth(title) > x0 + cardW - 8) title = title.substr(0, title.size() - 4) + "...";
        font.draw(img, textX, y, title, kColour[int(it.quality)]);
        y += font.height + 4;
        std::string sub = std::string(qualityName(it.quality)) + " " + slotName(it.slot) + ": " + it.base + ", level " +
                          std::to_string(it.itemLevel);
        if (shown != Finish::None) sub += ", " + std::string(finishName(shown));
        std::string clipped = sub;
        while (clipped.size() > 4 && textX + font.textWidth(clipped) > x0 + cardW - 8) clipped = clipped.substr(0, clipped.size() - 4) + "...";
        font.draw(img, textX, y, clipped, {150, 150, 150});
        y += font.height + 6;
        for (const std::string& line : it.describe()) {
            // Wrap long lines at the card's edge.
            std::string rest = line;
            while (!rest.empty() && y < y0 + cardH - font.height) {
                size_t cut = rest.size();
                while (cut > 0 && font.textWidth(rest.substr(0, cut)) > x0 + cardW - 10 - textX) {
                    const size_t sp = rest.rfind(' ', cut - 1);
                    cut = sp == std::string::npos ? cut - 1 : sp;
                }
                if (cut == 0) cut = rest.size();
                font.draw(img, textX, y, rest.substr(0, cut), {110, 110, 255});
                y += font.height + 2;
                rest = cut < rest.size() ? rest.substr(cut + 1) : "";
            }
        }
        std::printf("[%s %s] %s\n", qualityName(it.quality), slotName(it.slot), it.name.c_str());
    }
    writePpm(img, argv[2]);
    return 0;
}
