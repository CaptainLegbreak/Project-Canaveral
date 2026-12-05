#include "falloutmap.h"

#include <cctype>

namespace canaveral {

namespace {

struct Reader {
    const std::vector<uint8_t>& d;
    size_t p = 0;
    bool ok = true;
    int32_t i32() {
        if (p + 4 > d.size()) {
            ok = false;
            return 0;
        }
        const uint32_t v = (uint32_t(d[p]) << 24) | (uint32_t(d[p + 1]) << 16) | (uint32_t(d[p + 2]) << 8) | d[p + 3];
        p += 4;
        return int32_t(v);
    }
};

bool fail(std::string* error, const char* what) {
    if (error) *error = what;
    return false;
}

}  // namespace

bool parseMapTiles(const std::vector<uint8_t>& data, FalloutMap* out, std::string* error) {
    Reader r{data};
    FalloutMap m;
    m.version = r.i32();
    if (!r.ok || (m.version != 19 && m.version != 20)) return fail(error, "not a Fallout 1 or 2 map");
    if (data.size() < 4 + 16) return fail(error, "short header");
    for (int i = 0; i < 16 && data[4 + i]; ++i) m.name += char(data[4 + i]);
    r.p = 20;
    m.entranceTile = r.i32();
    m.entranceElevation = r.i32();
    m.entranceRotation = r.i32();
    const int localCount = r.i32();
    m.scriptIndex = r.i32();
    m.flags = r.i32();
    m.darkness = r.i32();
    const int globalCount = r.i32();
    r.i32();  // map id
    r.i32();  // last visit time
    r.p += 44 * 4;  // reserved
    if (!r.ok || r.p > data.size()) return fail(error, "short header");
    if (globalCount < 0 || localCount < 0 || globalCount > 100000 || localCount > 100000)
        return fail(error, "bad variable counts");
    for (int i = 0; i < globalCount; ++i) m.globalVars.push_back(r.i32());
    for (int i = 0; i < localCount; ++i) m.localVars.push_back(r.i32());
    if (!r.ok) return fail(error, "short variables");
    // An elevation is stored unless its flag (2, 4, 8) is set.
    for (int e = 0; e < FalloutMap::kElevations; ++e) {
        m.hasElevation[e] = (m.flags & (2 << e)) == 0;
        if (!m.hasElevation[e]) continue;
        auto& sq = m.squares[e];
        sq.resize(FalloutMap::kSquareSize * FalloutMap::kSquareSize);
        for (MapSquare& s : sq) {
            const uint32_t v = uint32_t(r.i32());
            const uint16_t roof = uint16_t(v >> 16), floor = uint16_t(v & 0xFFFF);
            s.roof = roof & 0xFFF;
            s.roofFlags = uint8_t((roof >> 12) & 0xE);  // the game clears the lowest roof flag on load
            s.floor = floor & 0xFFF;
            s.floorFlags = uint8_t(floor >> 12);
        }
        if (!r.ok) return fail(error, "short tile data");
    }
    m.scriptsOffset = r.p;
    *out = std::move(m);
    return true;
}

// Squares use the hex frame's origin: square column k (k = 99 - x) covers hex columns 2k and 2k+1, row y covers hex
// rows 2y and 2y+1; floor art is drawn 16 pixels left and 2 up of its first hex, roofs 96 pixels higher.
ScreenPos floorToScreen(int squareX, int squareY) {
    const int k = FalloutMap::kSquareSize - 1 - squareX;
    return {48 * k + 32 * squareY - 16, -12 * k + 24 * squareY - 2};
}

ScreenPos roofToScreen(int squareX, int squareY) {
    ScreenPos s = floorToScreen(squareX, squareY);
    s.y -= 96;
    return s;
}

std::vector<std::string> parseList(const std::vector<uint8_t>& data) {
    std::vector<std::string> out;
    std::string line;
    auto finish = [&]() {
        std::string name;
        for (char c : line) {
            if (c == ';' || std::isspace(static_cast<unsigned char>(c))) break;
            name += c;
        }
        out.push_back(name);
        line.clear();
    };
    for (uint8_t c : data) {
        if (c == '\n') finish();
        else if (c != '\r') line += char(c);
    }
    if (!line.empty()) finish();
    return out;
}

}  // namespace canaveral
