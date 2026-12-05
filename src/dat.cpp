#include "dat.h"

#include <algorithm>
#include <cctype>
#include <zlib.h>

namespace canaveral {

namespace {

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

void fail(std::string* error, const std::string& what) {
    if (error) *error = what;
}

}  // namespace

std::vector<uint8_t> lzssDecode(const uint8_t* src, size_t srcSize, size_t outSize) {
    std::vector<uint8_t> out;
    out.reserve(outSize);
    size_t i = 0;
    while (i + 2 <= srcSize && out.size() < outSize) {
        const int16_t n = int16_t((src[i] << 8) | src[i + 1]);
        i += 2;
        if (n == 0) break;
        if (n < 0) {
            const size_t len = std::min<size_t>(size_t(-n), srcSize - i);
            out.insert(out.end(), src + i, src + i + len);
            i += len;
            continue;
        }
        const size_t end = std::min<size_t>(i + size_t(n), srcSize);
        uint8_t window[4096];
        std::fill(window, window + 4096, uint8_t(' '));
        unsigned pos = 4078;
        while (i < end) {
            const uint8_t flags = src[i++];
            for (int bit = 0; bit < 8 && i < end; ++bit) {
                if (flags & (1 << bit)) {
                    const uint8_t c = src[i++];
                    out.push_back(c);
                    window[pos] = c;
                    pos = (pos + 1) & 0xFFF;
                } else {
                    if (i + 2 > end) {
                        i = end;
                        break;
                    }
                    const uint8_t lo = src[i], hi = src[i + 1];
                    i += 2;
                    const unsigned off = lo | ((hi & 0xF0u) << 4);
                    const unsigned len = (hi & 0x0Fu) + 3;
                    for (unsigned k = 0; k < len; ++k) {
                        const uint8_t c = window[(off + k) & 0xFFF];
                        out.push_back(c);
                        window[pos] = c;
                        pos = (pos + 1) & 0xFFF;
                    }
                }
            }
        }
    }
    if (out.size() > outSize) out.resize(outSize);
    return out;
}

std::string DatArchive::normalize(const std::string& name) {
    std::string s = name;
    for (char& c : s) {
        if (c == '/') c = '\\';
        c = char(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::unique_ptr<DatArchive> DatArchive::open(const std::string& path, std::string* error) {
    std::unique_ptr<DatArchive> dat(new DatArchive());
    dat->file_.open(path, std::ios::binary);
    if (!dat->file_) {
        fail(error, "cannot open " + path);
        return nullptr;
    }
    dat->file_.seekg(0, std::ios::end);
    dat->fileSize_ = uint64_t(dat->file_.tellg());
    // Fallout 2 ends with the directory size and the whole file's size; Fallout 1 doesn't.
    if (dat->fileSize_ >= 8) {
        uint8_t tail[8];
        dat->file_.seekg(int64_t(dat->fileSize_) - 8);
        dat->file_.read(reinterpret_cast<char*>(tail), 8);
        if (le32(tail + 4) == dat->fileSize_ && le32(tail) + 8 <= dat->fileSize_) {
            dat->format_ = Format::Fallout2;
            if (!dat->loadFallout2(error)) return nullptr;
            return dat;
        }
    }
    dat->format_ = Format::Fallout1;
    if (!dat->loadFallout1(error)) return nullptr;
    return dat;
}

bool DatArchive::loadFallout1(std::string* error) {
    // Header: directory count and three more words; then the directory names; then, per directory, a file count,
    // three more words, and the files (name, then attributes, offset, size, packed size).
    file_.clear();
    file_.seekg(0);
    auto readBytes = [&](void* p, size_t n) { return bool(file_.read(static_cast<char*>(p), std::streamsize(n))); };
    uint8_t head[16];
    if (!readBytes(head, 16)) return fail(error, "short Fallout 1 header"), false;
    const uint32_t dirCount = be32(head);
    if (dirCount == 0 || dirCount > 100000) return fail(error, "not a DAT archive"), false;
    std::vector<std::string> dirs;
    for (uint32_t d = 0; d < dirCount; ++d) {
        uint8_t len;
        if (!readBytes(&len, 1)) return fail(error, "short directory list"), false;
        std::string s(len, '\0');
        if (len && !readBytes(&s[0], len)) return fail(error, "short directory name"), false;
        dirs.push_back(s);
    }
    for (const std::string& dir : dirs) {
        uint8_t dh[16];
        if (!readBytes(dh, 16)) return fail(error, "short directory header"), false;
        const uint32_t count = be32(dh);
        for (uint32_t f = 0; f < count; ++f) {
            uint8_t len;
            if (!readBytes(&len, 1)) return fail(error, "short file list"), false;
            std::string name(len, '\0');
            if (len && !readBytes(&name[0], len)) return fail(error, "short file name"), false;
            uint8_t e[16];
            if (!readBytes(e, 16)) return fail(error, "short file entry"), false;
            Entry entry;
            entry.compressed = (be32(e) & 0x40) != 0;
            entry.offset = be32(e + 4);
            entry.size = be32(e + 8);
            entry.packed = be32(e + 12);
            entries_[normalize(dir == "." ? name : dir + "\\" + name)] = entry;
        }
    }
    return true;
}

bool DatArchive::loadFallout2(std::string* error) {
    uint8_t tail[8];
    file_.clear();
    file_.seekg(int64_t(fileSize_) - 8);
    file_.read(reinterpret_cast<char*>(tail), 8);
    const uint32_t treeSize = le32(tail);
    std::vector<uint8_t> tree(treeSize);
    file_.seekg(int64_t(fileSize_) - 8 - treeSize);
    if (!file_.read(reinterpret_cast<char*>(tree.data()), treeSize)) return fail(error, "short directory"), false;
    size_t p = 0;
    if (treeSize < 4) return fail(error, "empty directory"), false;
    const uint32_t count = le32(&tree[0]);
    p = 4;
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 4 > treeSize) return fail(error, "directory cut short"), false;
        const uint32_t len = le32(&tree[p]);
        p += 4;
        if (p + len + 13 > treeSize) return fail(error, "directory cut short"), false;
        std::string name(reinterpret_cast<const char*>(&tree[p]), len);
        p += len;
        Entry entry;
        entry.compressed = tree[p] != 0;
        entry.size = le32(&tree[p + 1]);
        entry.packed = le32(&tree[p + 5]);
        entry.offset = le32(&tree[p + 9]);
        p += 13;
        entries_[normalize(name)] = entry;
    }
    return true;
}

bool DatArchive::contains(const std::string& name) const { return entries_.count(normalize(name)) != 0; }

std::vector<std::string> DatArchive::names() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& kv : entries_) out.push_back(kv.first);
    return out;
}

bool DatArchive::read(const std::string& name, std::vector<uint8_t>* out) {
    auto it = entries_.find(normalize(name));
    if (it == entries_.end()) return false;
    const Entry& e = it->second;
    const uint32_t stored = e.compressed ? e.packed : e.size;
    if (uint64_t(e.offset) + stored > fileSize_) return false;
    std::vector<uint8_t> raw(stored);
    file_.clear();
    file_.seekg(e.offset);
    if (stored && !file_.read(reinterpret_cast<char*>(raw.data()), stored)) return false;
    if (!e.compressed) {
        *out = std::move(raw);
        return true;
    }
    if (format_ == Format::Fallout1) {
        *out = lzssDecode(raw.data(), raw.size(), e.size);
        return out->size() == e.size;
    }
    out->assign(e.size, 0);
    uLongf outLen = e.size;
    if (uncompress(out->data(), &outLen, raw.data(), raw.size()) != Z_OK || outLen != e.size) return false;
    return true;
}

}  // namespace canaveral
