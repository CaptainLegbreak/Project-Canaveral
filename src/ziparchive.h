// A minimal reader for zip archives, enough for Fallout Tactics' .bos files: the central directory, stored and
// deflated entries.
#pragma once

#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace canaveral {

class ZipArchive {
public:
    static std::unique_ptr<ZipArchive> open(const std::string& path, std::string* error = nullptr);
    // Names as stored, lower-cased, with forward slashes.
    std::vector<std::string> names() const;
    bool read(const std::string& name, std::vector<uint8_t>* out);

private:
    struct Entry {
        uint16_t method = 0;
        uint32_t packed = 0, size = 0, localHeader = 0;
    };
    std::ifstream file_;
    std::map<std::string, Entry> entries_;
};

}  // namespace canaveral
