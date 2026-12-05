// Fallout's DAT archives. Fallout 1's are big-endian with LZSS-compressed entries; Fallout 2's are little-endian,
// zlib-compressed, with the directory at the end of the file. DatArchive::open tells them apart.
#pragma once

#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace canaveral {

class DatArchive {
public:
    enum class Format { Fallout1, Fallout2 };

    // Opens an archive; returns nullptr (and sets error) when the file isn't a DAT of either kind.
    static std::unique_ptr<DatArchive> open(const std::string& path, std::string* error = nullptr);

    Format format() const { return format_; }
    // Entry names are upper-case with backslashes, e.g. "ART\\CRITTERS\\HMJMPSAA.FRM".
    bool contains(const std::string& name) const;
    std::vector<std::string> names() const;
    // The entry's bytes, decompressed; false when missing or damaged.
    bool read(const std::string& name, std::vector<uint8_t>* out);

private:
    struct Entry {
        bool compressed = false;
        uint32_t offset = 0;
        uint32_t size = 0;    // unpacked
        uint32_t packed = 0;  // stored
    };

    bool loadFallout1(std::string* error);
    bool loadFallout2(std::string* error);
    static std::string normalize(const std::string& name);

    std::ifstream file_;
    uint64_t fileSize_ = 0;
    Format format_ = Format::Fallout1;
    std::map<std::string, Entry> entries_;
};

// Fallout 1's LZSS: blocks with a big-endian 16-bit header (positive: that many compressed bytes follow; negative:
// that many raw bytes; zero: end), a 4096-byte window filled with spaces and started at 4078, and flag bytes whose
// set bits mark literals. Exposed for tests.
std::vector<uint8_t> lzssDecode(const uint8_t* src, size_t srcSize, size_t outSize);

}  // namespace canaveral
