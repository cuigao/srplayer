#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr {

struct KgoInstruction {
    std::uint32_t offset = 0;              // byte offset inside the function code
    std::uint32_t size = 0;                // opcode word + inline operand
    std::uint16_t opcode = 0;
    const char* name = "UNKNOWN";
    bool known = false;
    std::int32_t operand = 0;              // PUSH immediate or jump delta
    std::uint32_t target = 0;              // absolute target when isJump
    bool isJump = false;
    bool argsKnown = false;
    std::uint8_t args = 0;
    std::uint8_t repush = 0;
};

struct KgoDisassembly {
    std::vector<KgoInstruction> instructions;
    std::vector<std::string> problems;
    bool complete = false; // decoded exactly codeSize bytes
};

// Linear disassembly of one function body.
KgoDisassembly disassembleKgo(const std::uint8_t* code, std::size_t size);

} // namespace sr
