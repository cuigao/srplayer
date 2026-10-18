#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sr {

struct HyPackEntry {
    std::string name;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
    std::uint32_t unpackedSize = 0;
    std::uint8_t compression = 0;
};

class HyPack {
public:
    static HyPack open(const std::filesystem::path& path);

    const std::vector<HyPackEntry>& entries() const { return entries_; }
    const HyPackEntry* find(const std::string& name) const;
    std::vector<std::uint8_t> read(const HyPackEntry& entry) const;
    std::vector<std::uint8_t> read(const std::string& name) const;

private:
    std::vector<std::uint8_t> data_;
    std::vector<HyPackEntry> entries_;
};

} // namespace sr
