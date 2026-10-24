#include "core/kgo.h"

#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr {
namespace {

constexpr std::size_t kFixedHeaderSize = 0x40;
constexpr std::size_t kSceneFixedSize = 22;
constexpr std::size_t kFunctionFixedSize = 10;
constexpr std::size_t kSceneTableHeaderSize = 0x1C;

std::string hexValue(std::size_t value) {
    std::string out = "0x";
    static const char* digits = "0123456789abcdef";
    for (int shift = static_cast<int>(sizeof(std::size_t) * 8) - 4; shift >= 0; shift -= 4) {
        out.push_back(digits[(value >> shift) & 0xF]);
    }
    while (out.size() > 2 && out[2] == '0') {
        out.erase(out.begin() + 2);
    }
    return out;
}

class Reader {
public:
    Reader(const std::vector<std::uint8_t>& data, std::string label)
        : data_(data), label_(std::move(label)) {}

    std::size_t size() const { return data_.size(); }

    void expect(bool condition, const std::string& what) const {
        if (!condition) {
            throw std::runtime_error(label_ + ": " + what);
        }
    }

    std::uint8_t u8(std::size_t off) const {
        expect(off + 1 <= data_.size(), "truncated byte at " + hexValue(off));
        return data_[off];
    }

    std::uint16_t u16(std::size_t off) const {
        expect(off + 2 <= data_.size(), "truncated u16 at " + hexValue(off));
        return static_cast<std::uint16_t>(data_[off]) |
               static_cast<std::uint16_t>(data_[off + 1] << 8);
    }

    std::uint32_t u32(std::size_t off) const {
        expect(off + 4 <= data_.size(), "truncated u32 at " + hexValue(off));
        return static_cast<std::uint32_t>(data_[off]) |
               (static_cast<std::uint32_t>(data_[off + 1]) << 8) |
               (static_cast<std::uint32_t>(data_[off + 2]) << 16) |
               (static_cast<std::uint32_t>(data_[off + 3]) << 24);
    }

    std::string ascii(std::size_t off, std::size_t len) const {
        expect(off + len <= data_.size(), "truncated string at " + hexValue(off));
        return std::string(reinterpret_cast<const char*>(data_.data() + off), len);
    }

    // Reads up to the first NUL inside [off, off + len).
    std::string fixedString(std::size_t off, std::size_t len) const {
        expect(off + len <= data_.size(), "truncated string at " + hexValue(off));
        std::size_t used = 0;
        while (used < len && data_[off + used] != 0) {
            ++used;
        }
        return std::string(reinterpret_cast<const char*>(data_.data() + off), used);
    }

    bool zeroRange(std::size_t from, std::size_t to) const {
        expect(to <= data_.size() && from <= to, "range out of bounds");
        for (std::size_t i = from; i < to; ++i) {
            if (data_[i] != 0) {
                return false;
            }
        }
        return true;
    }

private:
    const std::vector<std::uint8_t>& data_;
    std::string label_;
};

KgoScene readSceneRecord(const Reader& r, std::size_t off, std::size_t limit) {
    r.expect(off + kSceneFixedSize <= limit, "scene record past end of area");
    KgoScene scene;
    scene.recordOffset = static_cast<std::uint32_t>(off);
    const std::uint16_t recordSize = r.u16(off);
    scene.scriptNumber = r.u16(off + 2);
    scene.nameAlloc = r.u16(off + 6);
    scene.handle = r.u32(off + 8);
    scene.sceneId = r.u16(off + 0x0E);
    scene.sceneGroup = r.u16(off + 0x10);
    scene.sceneIdAlt = r.u16(off + 0x12);
    scene.sceneExtra = r.u16(off + 0x14);

    r.expect(recordSize >= kSceneFixedSize, "scene record too small");
    r.expect(recordSize == kSceneFixedSize + scene.nameAlloc,
             "scene record size does not match name allocation");
    r.expect(off + recordSize <= limit, "scene record past end of area");
    scene.name = r.fixedString(off + kSceneFixedSize, scene.nameAlloc);
    return scene;
}

std::vector<std::uint8_t> readFileBytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("kgo: cannot open " + path.string());
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(size);
    if (size != 0 &&
        !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("kgo: cannot read " + path.string());
    }
    return data;
}

} // namespace

const char* kgoSpecialKindName(std::uint16_t kind) {
    switch (kind) {
    case 2:
        return "func";
    case 3:
        return "scene";
    default:
        return "unknown";
    }
}

KgoScript parseKgo(const std::vector<std::uint8_t>& bytes) {
    const Reader r(bytes, "kgo");
    KgoScript script;
    KgoHeader& h = script.header;

    r.expect(bytes.size() >= kFixedHeaderSize, "file shorter than 0x40 bytes");

    h.tag = r.ascii(0, 4);
    r.expect(h.tag == "SR10", "unsupported tag '" + h.tag + "'");

    h.fileSize = r.u32(0x04);
    h.scriptNumber = r.u32(0x08);
    h.buildTime = r.u32(0x0C);
    h.fixedHeaderSize = r.u32(0x10);
    h.sceneBytes = r.u32(0x14);
    h.sceneCount = r.u32(0x18);
    h.headerSize = r.u32(0x1C);
    h.functionDataSize = r.u32(0x20);
    h.functionCount = r.u32(0x24);
    h.textOffset = r.u32(0x28);
    h.textLength = r.u32(0x2C);
    h.specialStringCount = r.u32(0x30);
    h.textSectionOffset = r.u32(0x34);
    h.textSectionSize = r.u32(0x38);
    h.messageCount = r.u32(0x3C);

    r.expect(h.fileSize == bytes.size(), "header file size does not match actual size");
    r.expect(h.fixedHeaderSize == kFixedHeaderSize,
             "unsupported fixed header size " + hexValue(h.fixedHeaderSize) +
                 " (only the 0x40 SR10 layout is implemented)");
    r.expect(h.headerSize >= h.fixedHeaderSize, "header size below fixed header size");
    r.expect(h.headerSize <= bytes.size(), "header size past end of file");
    r.expect(h.headerSize % 16 == 0, "header size is not 16-byte aligned");
    r.expect(h.functionDataSize % 16 == 0, "function data size is not 16-byte aligned");
    r.expect(h.textOffset == h.headerSize + h.functionDataSize,
             "text offset does not follow function data");
    r.expect(h.textOffset + h.textLength <= bytes.size(), "special string area past end of file");
    r.expect(h.textSectionOffset + h.textSectionSize <= bytes.size(),
             "text section past end of file");
    r.expect(h.textSectionOffset >= h.textOffset + h.textLength,
             "text section overlaps special strings");

    // Scene records.
    std::size_t off = h.fixedHeaderSize;
    std::size_t sceneBytes = 0;
    for (std::uint32_t i = 0; i < h.sceneCount; ++i) {
        const KgoScene scene = readSceneRecord(r, off, h.headerSize);
        const std::uint16_t recordSize = r.u16(off);
        r.expect(scene.scriptNumber == h.scriptNumber, "scene record script number mismatch");
        r.expect(r.u16(off + 0x04) == 0, "scene record field 0x04 is not zero");
        r.expect(r.u16(off + 0x0C) == 0, "scene record field 0x0C is not zero");
        sceneBytes += recordSize;
        script.scenes.push_back(scene);
        off += recordSize;
    }
    r.expect(off <= h.headerSize, "scene records past end of header");
    r.expect(h.headerSize - off <= 15, "scene padding too large");
    r.expect(r.zeroRange(off, h.headerSize), "scene padding is not zero");
    r.expect(sceneBytes == h.sceneBytes, "scene record bytes do not match header");

    // Function blocks.
    off = h.headerSize;
    const std::size_t functionEnd = h.headerSize + h.functionDataSize;
    for (std::uint32_t i = 0; i < h.functionCount; ++i) {
        r.expect(off + kFunctionFixedSize <= functionEnd, "function block past end of area");
        KgoFunction fn;
        fn.blockOffset = static_cast<std::uint32_t>(off);
        fn.blockSize = r.u32(off);
        fn.nameAlloc = r.u16(off + 4);
        fn.codeSize = r.u32(off + 6);
        const std::size_t bodyOffset = kFunctionFixedSize + fn.nameAlloc;
        fn.codeOffset = static_cast<std::uint32_t>(off + bodyOffset);
        fn.name = r.fixedString(off + kFunctionFixedSize, fn.nameAlloc);

        r.expect(fn.blockSize % 16 == 0, "function block size is not 16-byte aligned");
        r.expect(bodyOffset + fn.codeSize <= fn.blockSize, "function code past end of block");
        r.expect(off + fn.blockSize <= functionEnd, "function block past end of area");
        r.expect(r.zeroRange(off + bodyOffset + fn.codeSize, off + fn.blockSize),
                 "function padding is not zero");
        off += fn.blockSize;
        script.functions.push_back(fn);
    }
    r.expect(off == functionEnd, "function blocks do not fill the function data area");

    // Special strings: u16 size, u16 kind, NUL terminated text.
    off = h.textOffset;
    const std::size_t specialEnd = h.textOffset + h.textLength;
    for (std::uint32_t i = 0; i < h.specialStringCount; ++i) {
        r.expect(off + 4 <= specialEnd, "special string block past end of area");
        const std::uint16_t blockSize = r.u16(off);
        r.expect(blockSize >= 4, "special string block too small");
        r.expect(off + blockSize <= specialEnd, "special string block past end of area");
        KgoSpecialString entry;
        entry.kind = r.u16(off + 2);
        entry.offset = static_cast<std::uint32_t>(off - h.textOffset);
        entry.size = blockSize;
        entry.text = r.fixedString(off + 4, static_cast<std::size_t>(blockSize) - 4);
        script.specialStrings.push_back(std::move(entry));
        off += blockSize;
    }
    r.expect(off == specialEnd, "special strings do not fill their area");

    // Message table: u16 size + NUL terminated text, 1-based in the VM.
    off = h.textSectionOffset;
    const std::size_t messageEnd = h.textSectionOffset + h.textSectionSize;
    for (std::uint32_t i = 0; i < h.messageCount; ++i) {
        r.expect(off + 2 <= messageEnd, "message block past end of area");
        const std::uint16_t blockSize = r.u16(off);
        r.expect(blockSize >= 2, "message block too small");
        r.expect(off + blockSize <= messageEnd, "message block past end of area");
        script.messages.push_back(
            r.fixedString(off + 2, static_cast<std::size_t>(blockSize) - 2));
        off += blockSize;
    }
    r.expect(off == messageEnd, "message table does not fill its area");

    return script;
}

KgoScript loadKgoFile(const std::filesystem::path& path) {
    return parseKgo(readFileBytes(path));
}

KgoScript loadKgoEntry(const HyPack& pack, const std::string& entry) {
    return parseKgo(pack.read(entry));
}

SceneTable parseSceneTable(const std::vector<std::uint8_t>& bytes) {
    const Reader r(bytes, "Scene.tbl");
    SceneTable table;

    r.expect(bytes.size() >= kSceneTableHeaderSize, "Scene.tbl shorter than header");
    table.tag = r.ascii(0, 4);
    table.dataSize = r.u32(0x04);
    table.entryCount = r.u32(0x08);
    for (std::size_t i = 0; i < table.unknown.size(); ++i) {
        table.unknown[i] = r.u32(0x0C + i * 4);
    }
    r.expect(table.dataSize == bytes.size() - kSceneTableHeaderSize,
             "Scene.tbl data size does not match file size");

    std::size_t off = kSceneTableHeaderSize;
    for (std::uint32_t i = 0; i < table.entryCount; ++i) {
        const KgoScene scene = readSceneRecord(r, off, bytes.size());
        table.entries.push_back(scene);
        off += r.u16(off);
        r.expect(off <= bytes.size(), "Scene.tbl record past end of file");
    }
    r.expect(off == bytes.size(), "Scene.tbl records do not fill the file");
    return table;
}

SceneTable loadSceneTableFile(const std::filesystem::path& path) {
    return parseSceneTable(readFileBytes(path));
}

SceneTable loadSceneTableEntry(const HyPack& pack, const std::string& entry) {
    return parseSceneTable(pack.read(entry));
}

} // namespace sr
