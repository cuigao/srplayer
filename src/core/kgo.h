#pragma once

#include "core/hypack.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sr {

// A scene descriptor record. The exact same 32-bit record layout appears in the
// .kgo variable header and in Scene.tbl.
//
// Steam `SR10` layout (22-byte fixed part + name):
//   0x00 u16 recordSize      (== 22 + nameAlloc)
//   0x02 u16 scriptNumber
//   0x04 u16 zero
//   0x06 u16 nameAlloc
//   0x08 u32 handle          semantics unknown; monotonic inside one script
//   0x0C u16 zero
//   0x0E u16 sceneId
//   0x10 u16 sceneGroup      constant inside one script
//   0x12 u16 sceneIdAlt      zero or a copy of sceneId
//   0x14 u16 sceneExtra      zero or 2200 in the scripts that set sceneIdAlt
//   0x16 char name[nameAlloc] NUL terminated, zero padded
struct KgoScene {
    std::string name;
    std::uint32_t recordOffset = 0;
    std::uint16_t scriptNumber = 0;
    std::uint16_t nameAlloc = 0;
    std::uint32_t handle = 0;
    std::uint16_t sceneId = 0;
    std::uint16_t sceneGroup = 0;
    std::uint16_t sceneIdAlt = 0;
    std::uint16_t sceneExtra = 0;
};

// One compiled function block.
//
//   0x00 u32 blockSize       (16-byte aligned, includes trailing zero padding)
//   0x04 u16 nameAlloc
//   0x06 u32 codeSize        (bytecode length, excludes trailing padding)
//   0x0A char name[nameAlloc]
//   ....     bytecode[codeSize]
//   ....     zero padding up to blockSize
struct KgoFunction {
    std::string name;
    std::uint32_t blockOffset = 0;
    std::uint32_t blockSize = 0;
    std::uint32_t nameAlloc = 0;
    std::uint32_t codeSize = 0;
    std::uint32_t codeOffset = 0;
};

struct KgoHeader {
    std::string tag;                    // [0x00] "SR10"
    std::uint32_t fileSize = 0;         // [0x04]
    std::uint32_t scriptNumber = 0;     // [0x08]
    std::uint32_t buildTime = 0;        // [0x0C] Unix time; TLWiki guesses "??CRC?"
    std::uint32_t fixedHeaderSize = 0;  // [0x10] 0x40 in this build
    std::uint32_t sceneBytes = 0;       // [0x14] unpadded size of the scene records
    std::uint32_t sceneCount = 0;       // [0x18]
    std::uint32_t headerSize = 0;       // [0x1C] fixed + scenes, 16-byte aligned
    std::uint32_t functionDataSize = 0; // [0x20]
    std::uint32_t functionCount = 0;    // [0x24]
    std::uint32_t textOffset = 0;       // [0x28] == headerSize + functionDataSize
    std::uint32_t textLength = 0;       // [0x2C]
    std::uint32_t specialStringCount = 0; // [0x30]
    std::uint32_t textSectionOffset = 0;  // [0x34]
    std::uint32_t textSectionSize = 0;    // [0x38]
    std::uint32_t messageCount = 0;       // [0x3C]
};

// Special string blocks carry a kind: 2 = function id, 3 = scene name.
struct KgoSpecialString {
    std::uint16_t kind = 0;
    std::uint32_t offset = 0; // byte offset inside the special string area
    std::uint32_t size = 0;   // full block size
    std::string text;
};

struct KgoScript {
    KgoHeader header;
    std::vector<KgoScene> scenes;
    std::vector<KgoFunction> functions;
    std::vector<KgoSpecialString> specialStrings;
    std::vector<std::string> messages; // 1-based in the VM; stored 0-based
};

struct SceneTable {
    std::string tag;
    std::uint32_t dataSize = 0;
    std::uint32_t entryCount = 0;
    std::array<std::uint32_t, 4> unknown{};
    std::vector<KgoScene> entries;
};

KgoScript parseKgo(const std::vector<std::uint8_t>& bytes);
KgoScript loadKgoFile(const std::filesystem::path& path);
KgoScript loadKgoEntry(const HyPack& pack, const std::string& entry);

SceneTable parseSceneTable(const std::vector<std::uint8_t>& bytes);
SceneTable loadSceneTableFile(const std::filesystem::path& path);
SceneTable loadSceneTableEntry(const HyPack& pack, const std::string& entry);

const char* kgoSpecialKindName(std::uint16_t kind);

} // namespace sr
