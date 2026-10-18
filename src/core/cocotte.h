#pragma once

#include <cstdint>
#include <vector>

namespace sr {

// Kogado Cocotte decoder (BWT + MTF + range coder).
// Throws std::runtime_error on malformed input.
std::vector<std::uint8_t> cocotteDecode(const std::vector<std::uint8_t>& input);

} // namespace sr
