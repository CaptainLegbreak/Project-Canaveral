#include "ziparchive.h"

#include <algorithm>
#include <cctype>
#include <zlib.h>

namespace canaveral {

namespace {

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

std::string normalize(std::string s) {
    for (char& c : s) {
        if (c == '\\') c = '/';
        c = char(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

}  // namespace

std::unique_ptr<ZipArchive> ZipArchive::open(const std::string& path, std::string* error) {
    std::unique_ptr<ZipArchive> z(new ZipArchive());
    z->file_.open(path, std::ios::binary);
    if (!z->file_) {
        if (error) *error = "cannot open " + path;
        return nullptr;
    }
    z->file_.seekg(0, std::ios::end);
    const int64_t size = z->file_.tellg();
    // The end-of-central-directory record sits in the last 64 KiB + 22 bytes.
    const int64_t tailSize = std::min<int64_t>(size, 65557);
    std::vector<uint8_t> tail(static_cast<size_t>(tailSize));
    z->file_.seekg(size - tailSize);
    z->file_.read(reinterpret_cast<char*>(tail.data()), tailSize);
    int64_t eocd = -1;
    for (int64_t i = tailSize - 22; i >= 0; --i)
        if (le32(&tail[size_t(i)]) == 0x06054b50) {
            eocd = i;
            break;
        }
    if (eocd < 0) {
        if (error) *error = "not a zip archive";
        return nullptr;
    }
    const uint8_t* e = &tail[size_t(eocd)];
    const uint16_t count = le16(e + 10);
    const uint32_t dirSize = le32(e + 12), dirOffset = le32(e + 16);
    std::vector<uint8_t> dir(dirSize);
    z->file_.seekg(dirOffset);
    if (!z->file_.read(reinterpret_cast<char*>(dir.data()), dirSize)) {
        if (error) *error = "short central directory";
        return nullptr;
    }
    size_t p = 0;
    for (int i = 0; i < count; ++i) {
        if (p + 46 > dir.size() || le32(&dir[p]) != 0x02014b50) {
            if (error) *error = "bad central directory";
            return nullptr;
        }
        Entry en;
        en.method = le16(&dir[p + 10]);
        en.packed = le32(&dir[p + 20]);
        en.size = le32(&dir[p + 24]);
        const uint16_t nameLen = le16(&dir[p + 28]), extraLen = le16(&dir[p + 30]), commentLen = le16(&dir[p + 32]);
        en.localHeader = le32(&dir[p + 42]);
        if (p + 46 + nameLen > dir.size()) return nullptr;
        const std::string name(reinterpret_cast<const char*>(&dir[p + 46]), nameLen);
        if (!name.empty() && name.back() != '/') z->entries_[normalize(name)] = en;
        p += 46 + nameLen + extraLen + commentLen;
    }
    return z;
}

std::vector<std::string> ZipArchive::names() const {
    std::vector<std::string> out;
    for (const auto& kv : entries_) out.push_back(kv.first);
    return out;
}

bool ZipArchive::read(const std::string& name, std::vector<uint8_t>* out) {
    auto it = entries_.find(normalize(name));
    if (it == entries_.end()) return false;
    const Entry& en = it->second;
    uint8_t lh[30];
    file_.clear();
    file_.seekg(en.localHeader);
    if (!file_.read(reinterpret_cast<char*>(lh), 30) || le32(lh) != 0x04034b50) return false;
    file_.seekg(int64_t(en.localHeader) + 30 + le16(lh + 26) + le16(lh + 28));
    std::vector<uint8_t> packed(en.packed);
    if (en.packed && !file_.read(reinterpret_cast<char*>(packed.data()), en.packed)) return false;
    if (en.method == 0) {
        *out = std::move(packed);
        return out->size() == en.size;
    }
    if (en.method != 8) return false;
    out->assign(en.size, 0);
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
    zs.next_in = packed.data();
    zs.avail_in = uInt(packed.size());
    zs.next_out = out->data();
    zs.avail_out = uInt(out->size());
    const int rc = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return rc == Z_STREAM_END && zs.total_out == en.size;
}

}  // namespace canaveral
