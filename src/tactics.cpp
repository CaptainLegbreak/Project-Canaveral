// Adapted from FreeFT (https://github.com/nadult/FreeFT), Copyright (C) Krzysztof Jakubowski, GPL-3.0.
// This file is under the GPL-3.0 (LICENSE-GPL-3.0.txt), not the MIT licence of the rest of the code.
// See NOTICE-FREEFT.txt.
#include "tactics.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cctype>
#include <cstring>
#include <zlib.h>

namespace canaveral {

namespace {

// Little-endian reader with bounds checks.
struct Reader {
    const uint8_t* d;
    size_t size;
    size_t p = 0;
    bool ok = true;
    bool need(size_t n) {
        if (p + n > size) ok = false;
        return ok;
    }
    uint8_t u8() { return need(1) ? d[p++] : 0; }
    int16_t i16() {
        if (!need(2)) return 0;
        const int16_t v = int16_t(d[p] | (d[p + 1] << 8));
        p += 2;
        return v;
    }
    int32_t i32() {
        if (!need(4)) return 0;
        const uint32_t v = uint32_t(d[p]) | (uint32_t(d[p + 1]) << 8) | (uint32_t(d[p + 2]) << 16) | (uint32_t(d[p + 3]) << 24);
        p += 4;
        return int32_t(v);
    }
    bool signature(const char* s, size_t n) {
        if (!need(n) || std::memcmp(d + p, s, n) != 0) return ok = false;
        p += n;
        return true;
    }
    std::string str(size_t n) {
        if (!need(n)) return {};
        std::string s(reinterpret_cast<const char*>(d + p), n);
        p += n;
        return s;
    }
};

bool fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}

// Number of parameters that follow an event code in a sequence's frame list.
int eventParams(int16_t code) {
    if (code == -2 || code == -5 || code == -3) return 1;  // stop, jump to frame, time of display
    if (code == -43) return 3;                             // fire
    return 0;
}

// Colours are stored as B, G, R, A.
Rgba colour(const uint8_t* p) { return {p[2], p[1], p[0], p[3]}; }

bool readZar(Reader& r, ZarImage* img, std::string* error) {
    if (!r.signature("<zar>\0", 6)) return fail(error, "missing <zar>");
    const uint8_t type = r.u8();
    r.u8();
    img->width = r.i32();
    img->height = r.i32();
    const uint8_t hasPalette = r.u8();
    if (type != 0x33 && type != 0x34) return fail(error, "unknown <zar> type");
    if (hasPalette) {
        const int32_t n = r.i32();
        if (n < 0 || n > 256 || !r.need(size_t(n) * 4)) return fail(error, "bad <zar> palette");
        r.p += size_t(n) * 4;  // the layer palettes are used instead
    }
    const uint32_t value = uint32_t(r.i32());
    img->defaultIndex = hasPalette ? uint8_t(value & 255) : 0;
    const int total = img->width * img->height;
    int done = 0;
    const size_t start = r.p;
    while (done < total && r.ok) {
        const uint8_t cmd = r.u8();
        const int n = cmd >> 2;
        switch (cmd & 3) {
            case 1:
            case 3: r.need(size_t(n)), r.p += r.ok ? size_t(n) : 0; break;
            case 2: r.need(size_t(n) * 2), r.p += r.ok ? size_t(n) * 2 : 0; break;
            default: break;
        }
        done += n;
    }
    if (!r.ok) return fail(error, "<zar> data cut short");
    img->runs.assign(r.d + start, r.d + r.p);
    return true;
}

Rgba blend(Rgba dst, Rgba src) {
    const int sa = src.a;
    auto mix = [&](int d, int s) { return uint8_t(((s - d) * sa + (d << 8)) >> 8); };
    return {mix(dst.r, src.r), mix(dst.g, src.g), mix(dst.b, src.b), uint8_t(((256 - dst.a) * sa + (dst.a << 8)) >> 8)};
}

}  // namespace

const ZarImage& TacticsCollection::layer(int frame, int dir, int l) const {
    const int count = frameCount * dirCount;
    const int index = frameMajor ? (frame * dirCount + dir) * 4 + l : dir * frameCount + l * count + frame;
    return images[size_t(index)];
}

int TacticsSprite::findSequence(const std::string& name) const {
    for (size_t i = 0; i < sequences.size(); ++i)
        if (sequences[i].name == name) return int(i);
    return -1;
}

bool parseTacticsSprite(const std::vector<uint8_t>& data, TacticsSprite* out, std::string* error) {
    Reader r{data.data(), data.size()};
    TacticsSprite s;
    if (!r.signature("<sprite>\0", 9)) return fail(error, "not a Tactics sprite");
    r.i16();  // type
    s.bboxZ = r.u8();
    s.bboxY = r.u8();
    s.bboxX = r.u8();
    s.offsetX = r.i32();
    s.offsetY = r.i32();
    r.str(3);
    const int32_t seqCount = r.i32();
    if (!r.ok || seqCount < 0 || seqCount > 10000) return fail(error, "bad sequence count");
    for (int n = 0; n < seqCount; ++n) {
        TacticsSequence seq;
        const int16_t frameCount = r.i16();
        r.i16();
        if (frameCount < 0) return fail(error, "bad frame count");
        std::vector<int16_t> raw(static_cast<size_t>(frameCount));
        for (auto& v : raw) v = r.i16();
        for (int f = 0; f < frameCount; ++f) {
            seq.frames.push_back(raw[size_t(f)]);
            f += eventParams(raw[size_t(f)]);
        }
        r.p += size_t(frameCount) * 4;  // per-frame values, unused
        const int32_t nameLen = r.i32();
        if (nameLen < 0 || nameLen > 256) return fail(error, "bad sequence name");
        seq.name = r.str(size_t(nameLen));
        seq.collection = r.i16();
        if (!r.ok) return fail(error, "sequences cut short");
        s.sequences.push_back(std::move(seq));
    }
    const int32_t colCount = r.i32();
    if (!r.ok || colCount < 0 || colCount > 1000) return fail(error, "bad collection count");
    std::vector<int32_t> offsets;
    for (int n = 0; n < colCount; ++n) {
        TacticsCollection c;
        if (!r.signature("<spranim>\0" "1\0", 12)) return fail(error, "missing <spranim>");
        offsets.push_back(r.i32());
        const int32_t nameLen = r.i32();
        if (nameLen < 0 || nameLen > 256) return fail(error, "bad collection name");
        c.name = r.str(size_t(nameLen));
        c.frameCount = r.i32();
        c.dirCount = r.i32();
        if (c.frameCount < 0 || c.dirCount < 0 || c.frameCount * c.dirCount > 100000)
            return fail(error, "bad collection size");
        for (int i = 0; i < c.frameCount * c.dirCount; ++i) {
            std::array<int, 4> rc{};
            for (int& v : rc) v = r.i32();
            c.rects.push_back(rc);
        }
        if (!r.ok) return fail(error, "collections cut short");
        s.collections.push_back(std::move(c));
    }
    for (int n = 0; n < colCount; ++n) {
        TacticsCollection& c = s.collections[size_t(n)];
        Reader h{data.data(), data.size(), size_t(offsets[size_t(n)])};
        if (!h.signature("<spranim_img>\0", 14)) return fail(error, "missing <spranim_img>");
        const int16_t type = h.i16();
        if (type != '1' && type != '2') return fail(error, "unknown image block type");
        c.frameMajor = type == '1';
        const size_t end = (n == colCount - 1) ? data.size() : size_t(offsets[size_t(n) + 1]);
        if (end < h.p) return fail(error, "bad image block");
        std::vector<uint8_t> plain;
        if (c.frameMajor) {
            plain.assign(data.begin() + long(h.p), data.begin() + long(end));
        } else {
            const int32_t plainSize = h.i32();
            if (plainSize < 0 || !h.ok) return fail(error, "bad image block size");
            plain.assign(size_t(plainSize), 0);
            uLongf len = uLongf(plainSize);
            if (uncompress(plain.data(), &len, data.data() + h.p, uLong(end - h.p)) != Z_OK || len != uLongf(plainSize))
                return fail(error, "image block doesn't decompress");
        }
        Reader ir{plain.data(), plain.size()};
        for (int l = 0; l < 4; ++l) {
            const int32_t palSize = ir.i32();
            if (palSize < 0 || palSize > 256 || !ir.need(size_t(palSize) * 4)) return fail(error, "bad layer palette");
            for (int i = 0; i < palSize; ++i) c.palettes[size_t(l)].push_back(colour(&plain[ir.p + size_t(i) * 4]));
            ir.p += size_t(palSize) * 4;
        }
        const int imageCount = c.frameCount * c.dirCount * 4;
        c.images.resize(size_t(imageCount));
        for (int i = 0; i < imageCount && ir.ok && ir.p < plain.size(); ++i) {
            const uint8_t kind = ir.u8();
            if (kind == 1) {
                ZarImage& img = c.images[size_t(i)];
                img.pointX = ir.i32();
                img.pointY = ir.i32();
                if (!readZar(ir, &img, error)) return false;
            } else if (kind == '<') {
                break;
            }
        }
        if (!ir.ok) return fail(error, "images cut short");
    }
    *out = std::move(s);
    return true;
}

void drawZar(RgbaImage& out, const ZarImage& img, const std::vector<Rgba>& pal) {
    auto colourAt = [&](uint8_t i) { return i < pal.size() ? pal[i] : Rgba{}; };
    const Rgba def = colourAt(img.defaultIndex);
    size_t p = 0;
    int pixel = 0;
    const int total = img.width * img.height;
    // Opaque runs replace what's under them; runs with alpha blend over it (FreeFT's rules).
    enum Mode { Replace, BlendIfCovered, Blend };
    auto put = [&](int idx, Rgba col, Mode mode) {
        const int x = img.pointX + idx % img.width, y = img.pointY + idx / img.width;
        if (x < 0 || y < 0 || x >= out.width || y >= out.height) return;
        Rgba& d = out.pixels[size_t(y) * out.width + x];
        if (mode == Replace) d = col;
        else if (mode == Blend || d.a) d = blend(d, col);
        else d = col;
    };
    while (p < img.runs.size() && pixel < total) {
        const uint8_t cmd = img.runs[p++];
        const int n = cmd >> 2;
        switch (cmd & 3) {
            case 0: break;
            case 1:
                for (int i = 0; i < n; ++i) {
                    Rgba col = colourAt(img.runs[p + size_t(i)]);
                    col.a = 255;
                    put(pixel + i, col, Replace);
                }
                p += size_t(n);
                break;
            case 2:
                for (int i = 0; i < n; ++i) {
                    Rgba col = colourAt(img.runs[p + size_t(i) * 2]);
                    col.a = img.runs[p + size_t(i) * 2 + 1];
                    put(pixel + i, col, BlendIfCovered);
                }
                p += size_t(n) * 2;
                break;
            case 3:
                for (int i = 0; i < n; ++i) {
                    Rgba col = def;
                    col.a = img.runs[p + size_t(i)];
                    put(pixel + i, col, Blend);
                }
                p += size_t(n);
                break;
        }
        pixel += n;
    }
}

RgbaImage composeTacticsFrame(const TacticsCollection& c, int frame, int dir,
                              const std::array<const std::vector<Rgba>*, 4>& palettes) {
    RgbaImage out;
    const auto& rc = c.rects[size_t(frame * c.dirCount + dir)];
    out.left = rc[0];
    out.top = rc[1];
    out.width = std::max(0, rc[2] - rc[0]);
    out.height = std::max(0, rc[3] - rc[1]);
    out.pixels.assign(size_t(out.width) * out.height, Rgba{});
    for (int l = 0; l < 4; ++l) {
        const ZarImage& img = c.layer(frame, dir, l);
        if (img.empty()) continue;
        const std::vector<Rgba>& pal = palettes[size_t(l)] ? *palettes[size_t(l)] : c.palettes[size_t(l)];
        if (pal.empty()) continue;
        drawZar(out, img, pal);
    }
    return out;
}

bool parseTacticsTile(const std::vector<uint8_t>& data, const std::string& name, TacticsTile* out, std::string* error) {
    Reader r{data.data(), data.size()};
    TacticsTile t;
    t.name = name;
    if (!r.signature("<tile>\0", 7)) return fail(error, "missing <tile>");
    const int16_t version = r.i16();  // "10" (then a zero), "9", "7", "6"...
    if (version == 0x3031) r.u8();
    t.sizeZ = r.u8();
    t.sizeY = r.u8();
    t.sizeX = r.u8();
    const int32_t posX = r.i32(), posY = r.i32();
    r.i32(), r.i32();  // width, height
    const uint8_t type = r.u8();
    t.material = r.u8();
    const uint8_t flags = r.u8();
    t.type = type < uint8_t(TacticsTileType::Unknown) ? TacticsTileType(type) : TacticsTileType::Unknown;
    t.seeThrough = (flags & 8) != 0;
    std::string lower = name;  // archive names come lower-cased
    for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
    t.invisible = lower.find("invisible tile") != std::string::npos;
    if (t.invisible) t.seeThrough = true;
    const int unknown = version == '9' ? 0 : version == '7' ? 2 : version == '6' ? 3 : 1;
    r.need(size_t(unknown));
    r.p += r.ok ? size_t(unknown) : 0;
    if (!r.signature("<tiledata>\0" "1\0", 12)) return fail(error, "missing <tiledata>");
    r.u8();
    const int32_t count = r.i32();
    if (count <= 0 || count > 4096) return fail(error, "bad frame count");
    for (int i = 0; i < count && r.ok; ++i) {
        TacticsTile::Frame f;
        if (!readZar(r, &f.image, error)) return false;
        f.x = r.i32();
        f.y = r.i32();
        t.frames.push_back(std::move(f));
    }
    const int32_t n = r.i32();
    if (!r.ok || n < 0 || n > 256 || !r.need(size_t(n) * 4)) return fail(error, "bad tile palette");
    for (int i = 0; i < n; ++i) t.palette.push_back(colour(r.d + r.p + size_t(i) * 4));
    r.p += size_t(n) * 4;
    // The art's place relative to the box's corner on screen (FreeFT: offset minus worldToScreen(size x, 0, size z)).
    int sx = 0, sy = 0;
    tacticsWorldToScreen(t.sizeX, 0, t.sizeZ, &sx, &sy);
    t.offsetX = posX - sx;
    t.offsetY = posY - sy;
    *out = std::move(t);
    return true;
}

RgbaImage drawTacticsTile(const TacticsTile& t, int frame) {
    RgbaImage out;
    if (t.frames.empty()) return out;
    const TacticsTile::Frame& f = t.frames[size_t(frame) % t.frames.size()];
    out.width = f.image.width;
    out.height = f.image.height;
    out.left = f.x - t.offsetX;
    out.top = f.y - t.offsetY;
    out.pixels.assign(size_t(out.width) * out.height, Rgba{});
    drawZar(out, f.image, t.palette);
    return out;
}

namespace {

bool gunzip(const uint8_t* d, size_t n, std::vector<uint8_t>* out) {
    z_stream zs{};
    if (inflateInit2(&zs, 15 + 32) != Z_OK) return false;  // zlib or gzip header
    zs.next_in = const_cast<Bytef*>(d);
    zs.avail_in = uInt(n);
    out->clear();
    uint8_t buf[65536];
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = buf;
        zs.avail_out = sizeof buf;
        rc = inflate(&zs, Z_NO_FLUSH);
        out->insert(out->end(), buf, buf + (sizeof buf - zs.avail_out));
    }
    inflateEnd(&zs);
    return rc == Z_STREAM_END || (rc == Z_BUF_ERROR && !out->empty());
}

}  // namespace

bool parseTacticsMap(const std::vector<uint8_t>& data, TacticsMap* out, std::string* error) {
    Reader h{data.data(), data.size()};
    if (!h.signature("<world>\0", 8)) return fail(error, "missing <world>");
    h.i16();
    h.u8();
    h.i32(), h.i32();
    if (!h.ok) return fail(error, "short header");
    std::vector<uint8_t> bytes;
    if (!gunzip(data.data() + h.p, data.size() - h.p, &bytes)) return fail(error, "bad compressed data");
    static const char kManager[] = "<mapManager>";  // with its zero, 13 bytes
    size_t at = std::string::npos;
    for (size_t i = 0; i + 13 <= bytes.size(); ++i)
        if (std::memcmp(bytes.data() + i, kManager, 13) == 0) {
            at = i;
            break;
        }
    if (at == std::string::npos) return fail(error, "no <mapManager>");
    Reader r{bytes.data(), bytes.size(), at + 13};
    r.need(2 + 49 + 12);
    r.p += r.ok ? 63 : 0;  // a header FreeFT doesn't use
    int protoCount = r.i32();
    r.i32();
    --protoCount;
    if (!r.ok || protoCount < 0 || protoCount > 100000) return fail(error, "bad tile count");
    TacticsMap m;
    for (int i = 0; i < protoCount && r.ok; ++i) {
        const int len = r.i32();
        if (len <= 0 || len > 1024) return fail(error, "bad tile name");
        m.tiles.push_back(r.str(size_t(len)));
        std::string& n = m.tiles.back();
        while (!n.empty() && n.back() == '\0') n.pop_back();
    }
    struct Params {
        int x, y, z;
    };
    std::vector<Params> params;
    for (int i = 0; i < protoCount && r.ok; ++i) {
        r.need(10);
        r.p += r.ok ? 10 : 0;  // "<tile>", a zero, "10", a zero
        Params p;
        p.z = r.u8();
        p.y = r.u8();
        p.x = r.u8();
        for (int k = 0; k < 5; ++k) r.i32();
        params.push_back(p);
    }
    r.need(28);
    r.p += r.ok ? 28 : 0;
    const int regions = r.i32();
    if (!r.ok || regions < 0 || regions > 100000) return fail(error, "bad region count");
    int minX = INT32_MAX, minY = INT32_MAX, minZ = INT32_MAX, maxX = INT32_MIN, maxY = INT32_MIN, maxZ = INT32_MIN;
    for (int g = 0; g < regions && r.ok; ++g) {
        r.need(11);
        r.p += r.ok ? 11 : 0;  // "<region>", a zero, "8", a zero
        const int count = r.i32();
        if (count < 0 || count > 1000000) return fail(error, "bad region size");
        for (int e = 0; e < count && r.ok; ++e) {
            const int tile = r.i16() - 1;
            r.i16();
            int mn[3], mx[3];
            for (int& v : mn) v = r.i32();
            for (int& v : mx) v = r.i32();
            for (int k = 0; k < 7; ++k) r.i32();
            if (tile < 0) continue;
            if (tile >= int(params.size())) return fail(error, "tile out of range");
            // Tactics' axes to FreeFT's: x and z swap and turn round.
            int px = mn[2], py = mn[1], pz = mn[0];
            const int sx = mx[2] - mn[2], sz = mx[0] - mn[0];
            px = -px - sx;
            pz = -pz - sz;
            TacticsMap::Placed pl;
            pl.tile = tile;
            pl.box = {px, py, pz, px + params[size_t(tile)].x, py + params[size_t(tile)].y, pz + params[size_t(tile)].z};
            minX = std::min(minX, px), minY = std::min(minY, py), minZ = std::min(minZ, pz);
            maxX = std::max(maxX, px + sx), maxY = std::max(maxY, mx[1]), maxZ = std::max(maxZ, pz + sz);
            m.placed.push_back(pl);
        }
    }
    if (!r.ok) return fail(error, "map data cut short");
    if (m.placed.empty()) return fail(error, "no tiles placed");
    for (TacticsMap::Placed& p : m.placed) {
        p.box.x -= minX, p.box.ex -= minX;
        p.box.y -= minY, p.box.ey -= minY;
        p.box.z -= minZ, p.box.ez -= minZ;
    }
    m.sizeX = maxX - minX;
    m.sizeY = maxY - minY;
    m.sizeZ = maxZ - minZ;
    *out = std::move(m);
    return true;
}

int tacticsDrawingOrder(const TacticsBox& a, const TacticsBox& b) {
    const int y = a.ey <= b.y ? -1 : b.ey <= a.y ? 1 : 0;
    if (y) {
        if (y == -1 && (b.ex <= a.x || b.ez <= a.z)) return y;
        if (y == 1 && (a.ex <= b.x || a.ez <= b.z)) return y;
        return y * 2;
    }
    const int x = a.ex <= b.x ? -1 : b.ex <= a.x ? 1 : 0;
    if (x) return x * 2;
    const int z = a.ez <= b.z ? -1 : b.ez <= a.z ? 1 : 0;
    return z * 2;
}

namespace {

// Depth-first visit for the topological order: `post` gets the finishing time; -1 on a cycle when detecting them.
int visit(const std::vector<int8_t>& graph, std::vector<std::array<int, 3>>& node, int count, int i, int time,
          bool detectCycles) {
    node[size_t(i)][2] = 1;  // on the stack
    for (int k = 0; k < count; ++k) {
        if (k == i || graph[size_t(i + k * count)] >= (detectCycles ? 0 : -1)) continue;
        if (node[size_t(k)][2] && detectCycles) return -1;
        if (node[size_t(k)][1]) continue;
        node[size_t(k)][1] = time++;
        time = visit(graph, node, count, k, time, detectCycles);
        if (time == -1) return -1;
    }
    node[size_t(i)][2] = 0;
    node[size_t(i)][0] = time++;
    return time;
}

}  // namespace

void drawTacticsScene(RgbaImage& out, const std::vector<TacticsSceneItem>& items) {
    const int kNode = 128;
    const int cols = (out.width + kNode - 1) / kNode, rows = (out.height + kNode - 1) / kNode;
    std::vector<std::vector<int>> cells(size_t(std::max(0, cols * rows)));
    for (size_t n = 0; n < items.size(); ++n) {
        const TacticsSceneItem& it = items[n];
        if (!it.image || it.image->width <= 0) continue;
        const int x0 = it.x - out.left, y0 = it.y - out.top;
        const int x1 = x0 + it.image->width, y1 = y0 + it.image->height;
        for (int cy = std::max(0, y0 / kNode - 1); cy < rows && cy * kNode < y1; ++cy)
            for (int cx = std::max(0, x0 / kNode - 1); cx < cols && cx * kNode < x1; ++cx)
                if ((cx + 1) * kNode > x0 && (cy + 1) * kNode > y0) cells[size_t(cy * cols + cx)].push_back(int(n));
    }
    std::vector<int8_t> graph;
    std::vector<std::array<int, 3>> node;
    for (int c = 0; c < cols * rows; ++c) {
        const std::vector<int>& list = cells[size_t(c)];
        const int count = int(list.size());
        if (!count) continue;
        graph.assign(size_t(count) * count, 0);
        bool anyWeak = false;
        auto overlap = [&](const TacticsSceneItem& a, const TacticsSceneItem& b) {
            return a.x < b.x + b.image->width && b.x < a.x + a.image->width && a.y < b.y + b.image->height &&
                   b.y < a.y + a.image->height;
        };
        for (int i = 0; i < count; ++i)
            for (int j = i + 1; j < count; ++j) {
                const TacticsSceneItem &a = items[size_t(list[size_t(i)])], &b = items[size_t(list[size_t(j)])];
                if (!overlap(a, b)) continue;
                const int res = tacticsDrawingOrder(a.box, b.box);
                graph[size_t(i + j * count)] = int8_t(res);
                graph[size_t(j + i * count)] = int8_t(-res);
                anyWeak |= res == 1 || res == -1;
            }
        for (;;) {
            node.assign(size_t(count), {0, 0, 0});
            int time = 1;
            for (int i = 0; i < count && time != -1; ++i) {
                if (node[size_t(i)][1]) continue;
                node[size_t(i)][1] = time++;
                time = visit(graph, node, count, i, time, anyWeak);
            }
            if (time != -1) break;
            anyWeak = false;  // a cycle: order by the certain edges only
        }
        std::vector<int> order(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) order[size_t(i)] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return node[size_t(a)][0] > node[size_t(b)][0]; });
        // Draw, clipped to the square.
        const int sx0 = c % cols * kNode, sy0 = c / cols * kNode;
        const int sx1 = std::min(out.width, sx0 + kNode), sy1 = std::min(out.height, sy0 + kNode);
        for (int i : order) {
            const TacticsSceneItem& it = items[size_t(list[size_t(i)])];
            const RgbaImage& img = *it.image;
            const int ox = it.x - out.left, oy = it.y - out.top;
            for (int y = std::max(sy0, oy); y < std::min(sy1, oy + img.height); ++y)
                for (int x = std::max(sx0, ox); x < std::min(sx1, ox + img.width); ++x) {
                    const Rgba p = img.pixels[size_t(y - oy) * img.width + (x - ox)];
                    if (!p.a) continue;
                    Rgba& d = out.pixels[size_t(y) * out.width + x];
                    d = p.a == 255 ? p : blend(d, p);
                }
        }
    }
}

}  // namespace canaveral
