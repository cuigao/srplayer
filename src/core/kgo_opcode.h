#pragma once

#include <cstddef>
#include <cstdint>

namespace sr {

// One entry of the .kgo VM instruction table.
//
// `args` is how many values the instruction pops from the argument stack,
// `repush` how many it pushes back (TLWiki "Repush" column).
// `operandBytes` is the size of the inline operand that follows the opcode word;
// only PUSH/JMP/JF/JT carry one in the Steam build (see specs/11-kgo-mnemonics.md).
struct KgoOpcode {
    std::uint16_t code = 0;
    const char* name = "UNKNOWN";
    std::uint8_t args = 0;
    std::uint8_t repush = 0;
    std::uint8_t operandBytes = 0;
    bool jump = false; // operand is a signed offset relative to the opcode
    // True when SR.exe dispatches the opcode but its argument/stack behaviour is
    // not documented. The analyser skips stack checks for such instructions.
    bool semanticsUnknown = false;
};

// Returns nullptr for opcode values that are not defined in this build.
const KgoOpcode* kgoOpcode(std::uint16_t code);

// Table access for tooling and documentation checks.
const KgoOpcode* kgoOpcodeTable();
std::size_t kgoOpcodeCount();

} // namespace sr
