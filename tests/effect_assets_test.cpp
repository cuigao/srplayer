#include "core/bmp.h"
#include "core/hypack.h"
#include "game/effect_assets.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

std::vector<std::uint8_t> makeBmp24(int width, int height) {
    const int rowStride = ((width * 3 + 3) / 4) * 4;
    const int dataSize = rowStride * height;
    std::vector<std::uint8_t> d(54 + dataSize, 0);
    d[0] = 'B';
    d[1] = 'M';
    const std::uint32_t fileSize = static_cast<std::uint32_t>(d.size());
    const std::uint32_t offset = 54;
    const std::uint32_t headerSize = 40;
    const std::uint32_t compression = 0;
    std::memcpy(d.data() + 2, &fileSize, 4);
    std::memcpy(d.data() + 10, &offset, 4);
    std::memcpy(d.data() + 14, &headerSize, 4);
    std::memcpy(d.data() + 18, &width, 4);
    std::memcpy(d.data() + 22, &height, 4);
    const std::uint16_t planes = 1;
    const std::uint16_t bpp = 24;
    std::memcpy(d.data() + 26, &planes, 2);
    std::memcpy(d.data() + 28, &bpp, 2);
    std::memcpy(d.data() + 30, &compression, 4);
    std::memcpy(d.data() + 34, &dataSize, 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::uint8_t* p = d.data() + offset + y * rowStride + x * 3;
            p[0] = static_cast<std::uint8_t>(10 + y * 60 + x * 30);  // B
            p[1] = static_cast<std::uint8_t>(20 + y * 60 + x * 30);  // G
            p[2] = static_cast<std::uint8_t>(30 + y * 60 + x * 30);  // R
        }
    }
    return d;
}

void testBmp() {
    auto bytes = makeBmp24(2, 2);
    sr::BmpImage img;
    expect(sr::decodeBmp(bytes.data(), bytes.size(), img), "decode 2x2 bmp");
    expect(img.width == 2 && img.height == 2, "bmp size");
    // Top-down output: y=0 is the top row, which is the last BMP row.
    expect(img.rgba[0] == 90 && img.rgba[1] == 80 && img.rgba[2] == 70 && img.rgba[3] == 255,
           "bmp top-left is RGB(90,80,70)");
    expect(img.rgba[4] == 120 && img.rgba[5] == 110 && img.rgba[6] == 100,
           "bmp top-right is RGB(120,110,100)");
}

void testWaterTables() {
    std::map<std::string, std::vector<std::uint8_t>> files;
    files["WaterDistTbl.bin"].assign(640u * 360u * 2u, 0);
    files["WaterSinTbl.bin"].resize(256);
    for (int i = 0; i < 256; ++i) {
        files["WaterSinTbl.bin"][static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>(i);
    }
    files["WaterMultiTbl.bin"].assign(32u * 255u, 127);

    const sr::game::EffectReader reader =
        [&files](const char* name, std::vector<std::uint8_t>& out) {
            const auto it = files.find(name);
            if (it == files.end()) {
                return false;
            }
            out = it->second;
            return true;
        };

    sr::game::WaterTableData water;
    expect(sr::game::loadWaterTables(reader, water), "load water tables");
    expect(water.ready(), "water tables ready");
    expect(water.sin[1] == 1, "sin table value");
    expect(water.dist.size() == 640u * 360u, "dist size");

    files["WaterDistTbl.bin"].resize(100);
    expect(!sr::game::loadWaterTables(reader, water), "reject wrong dist size");
}

void testEffectAssets() {
    std::map<std::string, std::vector<std::uint8_t>> files;
    files["WaterDistTbl.bin"].assign(640u * 360u * 2u, 0);
    files["WaterSinTbl.bin"].assign(256, 0);
    files["WaterMultiTbl.bin"].assign(32u * 255u, 127);
    files["HaloBack.bmp"] = makeBmp24(2, 2);

    const sr::game::EffectReader reader =
        [&files](const char* name, std::vector<std::uint8_t>& out) {
            const auto it = files.find(name);
            if (it == files.end()) {
                return false;
            }
            out = it->second;
            return true;
        };

    sr::game::EffectAssets assets;
    expect(sr::game::loadEffectAssets(reader, assets), "load effect assets");
    expect(assets.water.ready(), "effect water ready");
    expect(assets.haloBack.valid() && assets.haloBack.width == 2, "haloBack decoded");
    expect(!assets.haloBlueB.valid(), "missing halo stays invalid");
}

std::vector<std::uint8_t> buildPak(
    const std::map<std::string, std::vector<std::uint8_t>>& files) {
    struct Entry {
        std::string base;
        std::string ext;
        std::uint32_t offset = 0;
        std::uint32_t size = 0;
    };
    std::vector<std::uint8_t> data(16, 0);
    std::memcpy(data.data(), "HyPack", 6);
    const std::uint16_t version = 0x0300;
    std::memcpy(data.data() + 6, &version, 2);

    std::vector<Entry> entries;
    for (const auto& [name, bytes] : files) {
        Entry e;
        const std::size_t dot = name.find_last_of('.');
        e.base = dot == std::string::npos ? name : name.substr(0, dot);
        e.ext = dot == std::string::npos ? std::string() : name.substr(dot + 1);
        e.offset = static_cast<std::uint32_t>(data.size() - 0x10);
        e.size = static_cast<std::uint32_t>(bytes.size());
        data.insert(data.end(), bytes.begin(), bytes.end());
        entries.push_back(std::move(e));
    }

    const std::uint32_t indexStart = static_cast<std::uint32_t>(data.size());
    const std::uint32_t indexField = indexStart - 0x10;
    const std::uint32_t count = static_cast<std::uint32_t>(entries.size());
    std::memcpy(data.data() + 8, &indexField, 4);
    std::memcpy(data.data() + 12, &count, 4);
    data.resize(static_cast<std::size_t>(indexStart) + entries.size() * 48u, 0);

    for (std::size_t i = 0; i < entries.size(); ++i) {
        std::uint8_t* e = data.data() + indexStart + i * 48u;
        const std::size_t baseLen = std::min<std::size_t>(entries[i].base.size(), 0x15);
        std::memcpy(e, entries[i].base.data(), baseLen);
        const std::size_t extLen = std::min<std::size_t>(entries[i].ext.size(), 3);
        std::memcpy(e + 0x15, entries[i].ext.data(), extLen);
        std::memcpy(e + 0x18, &entries[i].offset, 4);
        std::memcpy(e + 0x1c, &entries[i].size, 4);
        std::memcpy(e + 0x20, &entries[i].size, 4);
        e[0x24] = 0;
    }
    return data;
}

void testPack() {
    std::map<std::string, std::vector<std::uint8_t>> files;
    files["WaterDistTbl.bin"].assign(640u * 360u * 2u, 0);
    files["WaterSinTbl.bin"].assign(256, 0);
    files["WaterMultiTbl.bin"].assign(32u * 255u, 127);
    files["HaloBack.bmp"] = makeBmp24(2, 2);

    const auto pakBytes = buildPak(files);
    const auto path = std::filesystem::temp_directory_path() / "sreffect_test.pak";
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(pakBytes.data()),
                  static_cast<std::streamsize>(pakBytes.size()));
    }
    try {
        const sr::HyPack pack = sr::HyPack::open(path);
        sr::game::EffectAssets assets;
        expect(sr::game::loadEffectAssetsFromPack(pack, assets), "load from pak");
        expect(assets.water.ready(), "pak water ready");
        expect(assets.haloBack.valid() && assets.haloBack.width == 2, "pak halo decoded");
    } catch (const std::exception& e) {
        expect(false, std::string("pak open failed: ") + e.what());
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

} // namespace

int main() {
    testBmp();
    testWaterTables();
    testEffectAssets();
    testPack();

    if (failures == 0) {
        std::cout << "effect_assets_test: ok\n";
        return 0;
    }
    std::cerr << "effect_assets_test: " << failures << " failure(s)\n";
    return 1;
}
