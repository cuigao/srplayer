#pragma once

#include "profile.h"

#include <cstdint>

namespace srvision {

// Parse the seven-segment score digits from a BGRA frame at absolute
// frame-local position (digit0X, digit0Y) using the same segment geometry as
// srpn-cpp / original game. Returns 0 when no digit is lit, matching the
// legacy parser; invalid/out-of-frame samples simply stay dark.
long long parseScoreBgra(const std::uint8_t* bgra, int pitch, int width, int height,
                         int digit0X, int digit0Y, const ScoreProfile& profile);

} // namespace srvision
