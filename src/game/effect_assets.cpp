#include "game/effect_assets.h"

#include "core/hypack.h"

#include <cstring>
#include <utility>

namespace sr::game {
namespace {

constexpr std::size_t kDistBytes = 640u * 360u * 2u;
constexpr std::size_t kSinBytes = 256u;
constexpr std::size_t kMultiBytes = 32u * 255u;

bool readBytes(const EffectReader& read, const char* name, std::vector<std::uint8_t>& out) {
    out.clear();
    return read != nullptr && read(name, out);
}

bool decodeImage(const EffectReader& read, const char* name, sr::BmpImage& out) {
    std::vector<std::uint8_t> bytes;
    if (!readBytes(read, name, bytes)) {
        return false;
    }
    return sr::decodeBmp(bytes.data(), bytes.size(), out);
}

} // namespace

bool loadWaterTables(const EffectReader& read, WaterTableData& out) {
    out = WaterTableData{};
    std::vector<std::uint8_t> dist;
    std::vector<std::uint8_t> sin;
    std::vector<std::uint8_t> multi;
    if (!readBytes(read, "WaterDistTbl.bin", dist) ||
        !readBytes(read, "WaterSinTbl.bin", sin) ||
        !readBytes(read, "WaterMultiTbl.bin", multi)) {
        return false;
    }
    if (dist.size() != kDistBytes || sin.size() != kSinBytes ||
        multi.size() != kMultiBytes) {
        return false;
    }
    out.dist.resize(kDistBytes / 2u);
    std::memcpy(out.dist.data(), dist.data(), kDistBytes);
    out.sin = std::move(sin);
    out.multi = std::move(multi);
    return out.ready();
}

void loadEffectImages(const EffectReader& read, EffectAssets& out) {
    (void)decodeImage(read, "HaloBack.bmp", out.haloBack);
    (void)decodeImage(read, "HaloBlueB.bmp", out.haloBlueB);
    (void)decodeImage(read, "HaloBlueS.bmp", out.haloBlueS);
    (void)decodeImage(read, "HaloGreen.bmp", out.haloGreen);
    (void)decodeImage(read, "HaloYellowB.bmp", out.haloYellowB);
    (void)decodeImage(read, "HaloYellowS.bmp", out.haloYellowS);
    (void)decodeImage(read, "Snow.bmp", out.snow);
}

bool loadEffectAssets(const EffectReader& read, EffectAssets& out) {
    out = EffectAssets{};
    const bool water = loadWaterTables(read, out.water);
    loadEffectImages(read, out);
    return water;
}

bool loadEffectAssetsFromPack(const sr::HyPack& pack, EffectAssets& out) {
    const EffectReader reader = [&pack](const char* name, std::vector<std::uint8_t>& bytes) {
        const sr::HyPackEntry* entry = pack.find(name);
        if (entry == nullptr) {
            return false;
        }
        try {
            bytes = pack.read(*entry);
        } catch (...) {
            return false;
        }
        return true;
    };
    return loadEffectAssets(reader, out);
}

} // namespace sr::game
