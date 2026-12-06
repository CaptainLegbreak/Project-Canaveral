#include "mpq.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

#include <zlib.h>

extern "C" {
#include "blast.h"
}

namespace canaveral {

namespace {

const std::array<uint32_t, 0x500>& cryptTable() {
    static const std::array<uint32_t, 0x500> t = [] {
        std::array<uint32_t, 0x500> r{};
        uint32_t seed = 0x00100001;
        for (int i = 0; i < 0x100; ++i)
            for (int j = 0, k = i; j < 5; ++j, k += 0x100) {
                seed = (seed * 125 + 3) % 0x2AAAAB;
                const uint32_t hi = (seed & 0xFFFF) << 16;
                seed = (seed * 125 + 3) % 0x2AAAAB;
                r[size_t(k)] = hi | (seed & 0xFFFF);
            }
        return r;
    }();
    return t;
}

uint32_t hashString(const std::string& s, uint32_t type) {
    uint32_t seed1 = 0x7FED7FED, seed2 = 0xEEEEEEEE;
    for (char c : s) {
        uint32_t ch = uint32_t(std::toupper(static_cast<unsigned char>(c == '/' ? '\\' : c)));
        seed1 = cryptTable()[size_t(type * 0x100 + ch)] ^ (seed1 + seed2);
        seed2 = ch + seed1 + seed2 + (seed2 << 5) + 3;
    }
    return seed1;
}

void decrypt(uint32_t* data, size_t words, uint32_t key) {
    uint32_t seed = 0xEEEEEEEE;
    for (size_t i = 0; i < words; ++i) {
        seed += cryptTable()[size_t(0x400 + (key & 0xFF))];
        const uint32_t ch = data[i] ^ (key + seed);
        key = ((~key << 0x15) + 0x11111111) | (key >> 0x0B);
        seed = ch + seed + (seed << 5) + 3;
        data[i] = ch;
    }
}

uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

struct BlastIn {
    const uint8_t* p;
    unsigned n;
};
unsigned blastIn(void* how, unsigned char** buf) {
    auto* in = static_cast<BlastIn*>(how);
    *buf = const_cast<unsigned char*>(in->p);
    const unsigned n = in->n;
    in->n = 0;
    return n;
}
int blastOut(void* how, unsigned char* buf, unsigned len) {
    auto* out = static_cast<std::vector<uint8_t>*>(how);
    out->insert(out->end(), buf, buf + len);
    return 0;
}

// One sector's compressed bytes (the first says how) into `size` bytes.
bool decompress(const uint8_t* p, size_t n, size_t size, std::vector<uint8_t>* out, bool imploded) {
    out->clear();
    if (imploded) {  // the old single-method flag: PKWARE DCL without a method byte
        BlastIn in{p, unsigned(n)};
        return blast(blastIn, &in, blastOut, out, nullptr, nullptr) == 0 && out->size() == size;
    }
    if (n == 0) return false;
    const uint8_t method = p[0];
    ++p, --n;
    if (method == 0x02) {
        out->resize(size);
        uLongf len = uLongf(size);
        return uncompress(out->data(), &len, p, uLong(n)) == Z_OK && len == size;
    }
    if (method == 0x08) {
        BlastIn in{p, unsigned(n)};
        return blast(blastIn, &in, blastOut, out, nullptr, nullptr) == 0 && out->size() == size;
    }
    return false;  // Huffman and ADPCM are for sounds, which Canaveral doesn't read from here
}

}  // namespace

bool MpqArchive::readAt(uint64_t at, size_t n, std::vector<uint8_t>* out) const {
    if (at + n > fileSize_) return false;
    out->resize(n);
    file_.clear();
    file_.seekg(std::streamoff(at));
    return n == 0 || bool(file_.read(reinterpret_cast<char*>(out->data()), std::streamsize(n)));
}

std::unique_ptr<MpqArchive> MpqArchive::open(const std::string& path) {
    auto a = std::unique_ptr<MpqArchive>(new MpqArchive);
    a->file_.open(path, std::ios::binary);
    if (!a->file_) return nullptr;
    a->file_.seekg(0, std::ios::end);
    a->fileSize_ = uint64_t(a->file_.tellg());
    // The header sits on a 512-byte boundary.
    std::vector<uint8_t> h;
    uint64_t at = 0;
    for (; at + 32 <= a->fileSize_; at += 512)
        if (a->readAt(at, 32, &h) && std::memcmp(h.data(), "MPQ\x1A", 4) == 0) break;
    if (at + 32 > a->fileSize_) return nullptr;
    a->base_ = uint32_t(at);
    a->sectorSize_ = 512u << (h[14] | h[15] << 8);
    const uint32_t hashPos = rd32(&h[16]), blockPos = rd32(&h[20]), hashCount = rd32(&h[24]), blockCount = rd32(&h[28]);
    std::vector<uint8_t> hb, bb;
    if (!a->readAt(at + hashPos, hashCount * 16ull, &hb) || !a->readAt(at + blockPos, blockCount * 16ull, &bb)) return nullptr;
    std::vector<uint32_t> ht(hashCount * 4), bt(blockCount * 4);
    std::memcpy(ht.data(), hb.data(), hb.size());
    std::memcpy(bt.data(), bb.data(), bb.size());
    decrypt(ht.data(), ht.size(), hashString("(hash table)", 3));
    decrypt(bt.data(), bt.size(), hashString("(block table)", 3));
    for (uint32_t i = 0; i < hashCount; ++i)
        a->hashes_.push_back({ht[i * 4], ht[i * 4 + 1], uint16_t(ht[i * 4 + 2]), uint16_t(ht[i * 4 + 2] >> 16), ht[i * 4 + 3]});
    for (uint32_t i = 0; i < blockCount; ++i) a->blocks_.push_back({bt[i * 4], bt[i * 4 + 1], bt[i * 4 + 2], bt[i * 4 + 3]});
    return a;
}

const MpqArchive::Hash* MpqArchive::find(const std::string& name) const {
    if (hashes_.empty()) return nullptr;
    const uint32_t start = hashString(name, 0) % uint32_t(hashes_.size());
    const uint32_t a = hashString(name, 1), b = hashString(name, 2);
    for (uint32_t i = start, n = 0; n < hashes_.size(); i = (i + 1) % uint32_t(hashes_.size()), ++n) {
        const Hash& h = hashes_[i];
        if (h.block == 0xFFFFFFFF) return nullptr;  // never used: the end of the chain
        if (h.a == a && h.b == b && h.block < blocks_.size()) return &h;
    }
    return nullptr;
}

bool MpqArchive::has(const std::string& name) const { return find(name) != nullptr; }

bool MpqArchive::read(const std::string& name, std::vector<uint8_t>* out) const {
    const Hash* h = find(name);
    if (!h) return false;
    const Block& b = blocks_[h->block];
    if (!(b.flags & 0x80000000u)) return false;
    std::vector<uint8_t> data_;
    if (!readAt(uint64_t(base_) + b.offset, b.packed, &data_)) return false;
    const size_t start = 0;
    const bool imploded = b.flags & 0x100, compressed = b.flags & 0x200, encrypted = b.flags & 0x10000,
               fixKey = b.flags & 0x20000, single = b.flags & 0x01000000;
    uint32_t key = 0;
    if (encrypted) {
        std::string base = name;
        const size_t slash = base.find_last_of("\\/");
        if (slash != std::string::npos) base = base.substr(slash + 1);
        key = hashString(base, 3);
        if (fixKey) key = (key + b.offset) ^ b.size;
    }
    out->clear();
    if (!(imploded || compressed)) {
        out->assign(data_.begin() + long(start), data_.begin() + long(start + b.size));
        if (encrypted) {
            for (size_t s = 0; s * sectorSize_ < out->size(); ++s) {
                const size_t len = std::min<size_t>(sectorSize_, out->size() - s * sectorSize_);
                std::vector<uint32_t> w(len / 4);
                std::memcpy(w.data(), out->data() + s * sectorSize_, w.size() * 4);
                decrypt(w.data(), w.size(), key + uint32_t(s));
                std::memcpy(out->data() + s * sectorSize_, w.data(), w.size() * 4);
            }
        }
        return true;
    }
    if (single) {
        std::vector<uint8_t> raw(data_.begin() + long(start), data_.begin() + long(start + b.packed));
        if (b.packed == b.size) return *out = raw, true;
        return decompress(raw.data(), raw.size(), b.size, out, imploded);
    }
    // Sectors: a table of offsets first (encrypted with the file's key less one).
    const size_t sectors = (b.size + sectorSize_ - 1) / sectorSize_;
    std::vector<uint32_t> offs(sectors + 1);
    if (start + offs.size() * 4 > data_.size()) return false;
    std::memcpy(offs.data(), &data_[start], offs.size() * 4);
    if (encrypted) decrypt(offs.data(), offs.size(), key - 1);
    out->reserve(b.size);
    std::vector<uint8_t> sector, plain;
    for (size_t s = 0; s < sectors; ++s) {
        if (offs[s + 1] < offs[s] || start + offs[s + 1] > data_.size()) return false;
        sector.assign(data_.begin() + long(start + offs[s]), data_.begin() + long(start + offs[s + 1]));
        if (encrypted) {
            std::vector<uint32_t> w(sector.size() / 4);
            std::memcpy(w.data(), sector.data(), w.size() * 4);
            decrypt(w.data(), w.size(), key + uint32_t(s));
            std::memcpy(sector.data(), w.data(), w.size() * 4);
        }
        const size_t want = std::min<size_t>(sectorSize_, b.size - s * sectorSize_);
        if (sector.size() >= want) {
            out->insert(out->end(), sector.begin(), sector.begin() + long(want));
        } else {
            if (!decompress(sector.data(), sector.size(), want, &plain, imploded)) return false;
            out->insert(out->end(), plain.begin(), plain.end());
        }
    }
    return out->size() == b.size;
}

bool MpqSet::read(const std::string& name, std::vector<uint8_t>* out) const {
    for (const auto& a : archives_)
        if (a->read(name, out)) return true;
    return false;
}

bool parseDc6(const std::vector<uint8_t>& d, Dc6* out) {
    if (d.size() < 24 || rd32(&d[0]) != 6) return false;
    out->directions = int(rd32(&d[16]));
    out->framesPerDirection = int(rd32(&d[20]));
    const size_t n = size_t(out->directions) * size_t(out->framesPerDirection);
    if (n == 0 || n > 4096 || 24 + n * 4 > d.size()) return false;
    out->frames.assign(n, {});
    for (size_t i = 0; i < n; ++i) {
        const size_t at = rd32(&d[24 + i * 4]);
        if (at + 32 > d.size()) return false;
        const uint32_t flip = rd32(&d[at]);
        Dc6Frame& f = out->frames[i];
        f.width = int(rd32(&d[at + 4]));
        f.height = int(rd32(&d[at + 8]));
        f.offsetX = int(int32_t(rd32(&d[at + 12])));
        f.offsetY = int(int32_t(rd32(&d[at + 16])));
        const size_t len = rd32(&d[at + 28]);
        if (f.width <= 0 || f.height <= 0 || f.width > 4096 || f.height > 4096 || at + 32 + len > d.size()) {
            f.width = f.height = 0;
            continue;
        }
        f.pixels.assign(size_t(f.width * f.height), 0);
        // Rows from the bottom up unless flipped; 0x80 ends a row, a high bit skips, otherwise a run of pixels.
        int x = 0, y = flip ? 0 : f.height - 1;
        const uint8_t* p = &d[at + 32];
        const uint8_t* end = p + len;
        while (p < end) {
            const uint8_t b = *p++;
            if (b == 0x80) {
                x = 0;
                y += flip ? 1 : -1;
            } else if (b & 0x80) {
                x += b & 0x7F;
            } else {
                for (int k = 0; k < b && p < end; ++k, ++x) {
                    const uint8_t c = *p++;
                    if (x < f.width && y >= 0 && y < f.height) f.pixels[size_t(y * f.width + x)] = c;
                }
            }
        }
    }
    return true;
}

bool parseD2Palette(const std::vector<uint8_t>& d, Palette256* out) {
    if (d.size() < 768) return false;
    for (int i = 0; i < 256; ++i) (*out)[size_t(i)] = {d[size_t(i * 3 + 2)], d[size_t(i * 3 + 1)], d[size_t(i * 3)]};
    return true;
}

void drawDc6(Image& img, const Dc6Frame& f, const Palette256& pal, int x, int y, int rows, int alpha) {
    const int firstRow = rows < 0 ? 0 : std::max(0, f.height - rows);
    for (int yy = firstRow; yy < f.height; ++yy) {
        const int ty = y + yy;
        if (ty < 0 || ty >= img.height) continue;
        for (int xx = 0; xx < f.width; ++xx) {
            const int tx = x + xx;
            if (tx < 0 || tx >= img.width) continue;
            const uint8_t c = f.pixels[size_t(yy * f.width + xx)];
            if (!c) continue;
            uint8_t* o = &img.rgb[size_t(ty * img.width + tx) * 3];
            const Rgb& rgb = pal[c];
            if (alpha >= 256) o[0] = rgb.r, o[1] = rgb.g, o[2] = rgb.b;
            else
                o[0] = uint8_t((o[0] * (256 - alpha) + rgb.r * alpha) >> 8), o[1] = uint8_t((o[1] * (256 - alpha) + rgb.g * alpha) >> 8),
                o[2] = uint8_t((o[2] * (256 - alpha) + rgb.b * alpha) >> 8);
        }
    }
}

bool D2Font::load(const MpqSet& mpq, const std::string& name) {
    std::vector<uint8_t> b;
    if (!mpq.read(name + ".dc6", &b) || !parseDc6(b, &glyphs)) return false;
    advance.assign(glyphs.frames.size(), 0);
    height = 0;
    for (size_t i = 0; i < glyphs.frames.size(); ++i) {
        advance[i] = glyphs.frames[i].width;
        height = std::max(height, glyphs.frames[i].height);
    }
    // The table's widths when it reads (Diablo II 1.10+: "Woo!", then 14-byte entries).
    if (mpq.read(name + ".tbl", &b) && b.size() > 12 && std::memcmp(b.data(), "Woo!", 4) == 0) {
        height = b[10] ? b[10] : height;
        for (size_t at = 12; at + 14 <= b.size(); at += 14) {
            const int code = b[at] | b[at + 1] << 8;
            const int w = b[at + 3];
            if (code >= 0 && code < int(advance.size())) advance[size_t(code)] = w;
        }
    }
    return true;
}

int D2Font::width(const std::string& s) const {
    int w = 0;
    for (unsigned char c : s) w += c < advance.size() ? advance[c] : 0;
    return w;
}

void D2Font::draw(Image& img, int x, int y, const std::string& s, Rgb colour, const Palette256& pal) const {
    for (unsigned char c : s) {
        if (c >= glyphs.frames.size()) continue;
        const Dc6Frame& f = glyphs.frames[c];
        // Glyphs are drawn from their baseline: the frame's bottom sits at y + height.
        const int top = y + height - f.height;
        for (int yy = 0; yy < f.height; ++yy) {
            const int ty = top + yy;
            if (ty < 0 || ty >= img.height) continue;
            for (int xx = 0; xx < f.width; ++xx) {
                const int tx = x + xx;
                if (tx < 0 || tx >= img.width) continue;
                const uint8_t p = f.pixels[size_t(yy * f.width + xx)];
                if (!p) continue;
                const Rgb& g = pal[p];
                const int lum = (g.r * 30 + g.g * 59 + g.b * 11) / 100;
                uint8_t* o = &img.rgb[size_t(ty * img.width + tx) * 3];
                o[0] = uint8_t(std::min(255, colour.r * lum / 200));
                o[1] = uint8_t(std::min(255, colour.g * lum / 200));
                o[2] = uint8_t(std::min(255, colour.b * lum / 200));
            }
        }
        x += c < advance.size() ? advance[c] : 0;
    }
}

}  // namespace canaveral
