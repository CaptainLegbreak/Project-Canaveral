// Checks the DAT/FRM readers on data built here (no game files needed).
#include "../src/dat.h"
#include "../src/frm.h"

#include <cstdio>
#include <cstring>

using namespace canaveral;

static int failures = 0;
#define CHECK(cond, msg)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            ++failures;                                                   \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);     \
        }                                                                 \
    } while (0)

static void be16(std::vector<uint8_t>& v, int x) { v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x)); }
static void be32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(uint8_t(x >> s)); }

int main() {
    // LZSS: a raw block, then a compressed block of 8 literals and one back-reference copying "ABC" three times.
    {
        std::vector<uint8_t> src;
        be16(src, -3);
        src.insert(src.end(), {'x', 'y', 'z'});
        std::vector<uint8_t> block = {0xFF, 'A', 'B', 'C', 'A', 'B', 'C', 'D', 'E', 0x00};
        // The literals went in at window positions 4078..4085; copy 6 bytes starting at 4078 ("ABCABC").
        const unsigned off = 4078, len = 6;
        block.push_back(uint8_t(off & 0xFF));
        block.push_back(uint8_t(((off >> 4) & 0xF0) | (len - 3)));
        be16(src, int(block.size()));
        src.insert(src.end(), block.begin(), block.end());
        be16(src, 0);
        const char* want = "xyzABCABCDEABCABC";
        std::vector<uint8_t> out = lzssDecode(src.data(), src.size(), std::strlen(want));
        CHECK(out.size() == std::strlen(want) && std::memcmp(out.data(), want, out.size()) == 0, "lzss");
    }
    // FRM: two directions with data, the rest sharing direction 0's; one 2x1 frame each.
    {
        std::vector<uint8_t> d;
        be32(d, 4);    // version
        be16(d, 12);   // fps
        be16(d, 1);    // action frame
        be16(d, 1);    // frames per direction
        for (int i = 0; i < 6; ++i) be16(d, i);        // shift x
        for (int i = 0; i < 6; ++i) be16(d, -i);       // shift y
        const uint32_t frameBytes = 12 + 2;
        for (int i = 0; i < 6; ++i) be32(d, i == 1 ? frameBytes : 0);
        be32(d, 2 * frameBytes);
        for (int dir = 0; dir < 2; ++dir) {
            be16(d, 2); be16(d, 1); be32(d, 2); be16(d, -1); be16(d, 3);
            d.push_back(uint8_t(10 + dir)); d.push_back(0);
        }
        Frm frm;
        CHECK(parseFrm(d, &frm), "frm parse");
        CHECK(frm.fps == 12 && frm.actionFrame == 1 && frm.framesPerDirection == 1, "frm header");
        CHECK(frm.shiftX[5] == 5 && frm.shiftY[5] == -5, "frm shifts");
        CHECK(frm.directions[1][0].pixels[0] == 11 && frm.directions[4][0].pixels[0] == 10, "frm shared directions");
        CHECK(frm.directions[0][0].offsetX == -1 && frm.directions[0][0].offsetY == 3, "frm offsets");
        d.resize(d.size() - 1);
        CHECK(!parseFrm(d, &frm), "frm cut short");
    }
    std::printf(failures ? "data: %d failures\n" : "data: all checks passed\n", failures);
    return failures ? 1 : 0;
}
