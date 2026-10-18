#include "core/hypack.h"

#include "core/cocotte.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr {
namespace {

std::uint16_t readU16(const std::vector<std::uint8_t>& data, std::size_t off) {
    if (off + 2 > data.size()) {
        throw std::runtime_error("HyPack: truncated u16");
    }
    return static_cast<std::uint16_t>(data[off]) |
           static_cast<std::uint16_t>(data[off + 1] << 8);
}

std::uint32_t readU32(const std::vector<std::uint8_t>& data, std::size_t off) {
    if (off + 4 > data.size()) {
        throw std::runtime_error("HyPack: truncated u32");
    }
    return static_cast<std::uint32_t>(data[off]) |
           (static_cast<std::uint32_t>(data[off + 1]) << 8) |
           (static_cast<std::uint32_t>(data[off + 2]) << 16) |
           (static_cast<std::uint32_t>(data[off + 3]) << 24);
}

std::string readName(const std::vector<std::uint8_t>& data, std::size_t off, std::size_t maxLen) {
    std::size_t len = 0;
    while (len < maxLen && data[off + len] != 0) {
        ++len;
    }
    return std::string(reinterpret_cast<const char*>(data.data() + off), len);
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::vector<std::uint8_t> readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("HyPack: cannot open " + path.string());
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(size);
    if (size != 0 && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("HyPack: cannot read " + path.string());
    }
    return data;
}

} // namespace

HyPack HyPack::open(const std::filesystem::path& path) {
    HyPack pack;
    pack.data_ = readFile(path);

    if (pack.data_.size() < 0x10) {
        throw std::runtime_error("HyPack: file too small");
    }
    const std::string magic(reinterpret_cast<const char*>(pack.data_.data()), 6);
    if (magic != "HyPack") {
        throw std::runtime_error("HyPack: bad magic");
    }

    const std::uint16_t version = readU16(pack.data_, 6);
    if (version != 0x0300 && version != 0x0301) {
        throw std::runtime_error("HyPack: unsupported version");
    }

    const std::uint32_t indexOffset = readU32(pack.data_, 8) + 0x10u;
    const std::uint32_t entryCount = readU32(pack.data_, 12);
    if (indexOffset > pack.data_.size()) {
        throw std::runtime_error("HyPack: index out of range");
    }

    constexpr std::size_t kEntrySize = 48;
    if (static_cast<std::size_t>(entryCount) * kEntrySize > pack.data_.size() - indexOffset) {
        throw std::runtime_error("HyPack: index truncated");
    }

    pack.entries_.reserve(entryCount);
    for (std::uint32_t i = 0; i < entryCount; ++i) {
        const std::size_t off = static_cast<std::size_t>(indexOffset) + i * kEntrySize;
        std::string name = readName(pack.data_, off, 0x15);
        const std::string ext = readName(pack.data_, off + 0x15, 3);
        if (name.empty()) {
            name = std::to_string(i);
        }
        if (!ext.empty()) {
            name += '.';
            name += ext;
        }

        HyPackEntry entry;
        entry.name = std::move(name);
        entry.offset = readU32(pack.data_, off + 0x18) + 0x10u;
        entry.unpackedSize = readU32(pack.data_, off + 0x1c);
        entry.size = readU32(pack.data_, off + 0x20);
        entry.compression = pack.data_[off + 0x24];

        if (static_cast<std::size_t>(entry.offset) + entry.size > pack.data_.size()) {
            throw std::runtime_error("HyPack: entry out of range: " + entry.name);
        }
        pack.entries_.push_back(std::move(entry));
    }

    return pack;
}

const HyPackEntry* HyPack::find(const std::string& name) const {
    const std::string wanted = lower(name);
    for (const auto& entry : entries_) {
        if (lower(entry.name) == wanted) {
            return &entry;
        }
    }
    return nullptr;
}

std::vector<std::uint8_t> HyPack::read(const HyPackEntry& entry) const {
    std::vector<std::uint8_t> raw(data_.begin() + static_cast<std::ptrdiff_t>(entry.offset),
                                  data_.begin() + static_cast<std::ptrdiff_t>(entry.offset + entry.size));

    switch (entry.compression) {
    case 0:
        return raw;
    case 2:
        return cocotteDecode(raw);
    case 3:
        for (auto& byte : raw) {
            byte = static_cast<std::uint8_t>(byte ^ 0xff);
        }
        return raw;
    case 1:
        throw std::runtime_error("HyPack: Mariel compression not implemented yet: " + entry.name);
    default:
        throw std::runtime_error("HyPack: unknown compression: " + entry.name);
    }
}

std::vector<std::uint8_t> HyPack::read(const std::string& name) const {
    const auto* entry = find(name);
    if (entry == nullptr) {
        throw std::runtime_error("HyPack: entry not found: " + name);
    }
    return read(*entry);
}

} // namespace sr
