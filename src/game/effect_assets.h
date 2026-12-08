#pragma once

#include "core/bmp.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sr {
class HyPack;
}

namespace sr::game {

// Raw tables extracted from the original Game.pak (never committed).
struct WaterTableData {
    std::vector<std::int16_t> dist;   // 640*360
    std::vector<std::uint8_t> sin;    // 256
    std::vector<std::uint8_t> multi;  // 32*255

    bool ready() const {
        return dist.size() == 640u * 360u && sin.size() == 256u &&
               multi.size() == 32u * 255u;
    }
};

struct EffectAssets {
    WaterTableData water;
    sr::BmpImage haloBack;
    sr::BmpImage haloBlueB;
    sr::BmpImage haloBlueS;
    sr::BmpImage haloGreen;
    sr::BmpImage haloYellowB;
    sr::BmpImage haloYellowS;
    sr::BmpImage snow;
};

// Reads one resource by name (name is the Game.pak entry name).
using EffectReader = std::function<bool(const char* name, std::vector<std::uint8_t>& out)>;

bool loadWaterTables(const EffectReader& read, WaterTableData& out);

// Best-effort: decodes the halos/snow, leaves missing images empty.
void loadEffectImages(const EffectReader& read, EffectAssets& out);

bool loadEffectAssets(const EffectReader& read, EffectAssets& out);

// Reads the effects from an opened Game.pak (HyPack).
bool loadEffectAssetsFromPack(const sr::HyPack& pack, EffectAssets& out);

} // namespace sr::game
