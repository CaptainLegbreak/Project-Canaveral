// Adapted from FreeFT (https://github.com/nadult/FreeFT), Copyright (C) Krzysztof Jakubowski, GPL-3.0.
// This file is under the GPL-3.0 (LICENSE-GPL-3.0.txt), not the MIT licence of the rest of the code.
// See NOTICE-FREEFT.txt.
#include "tactics.h"

#include <algorithm>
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

}  // namespace canaveral
