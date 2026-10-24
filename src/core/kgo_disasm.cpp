#include "core/kgo_disasm.h"

#include "core/kgo_opcode.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace sr {
namespace {

std::string hexValue(std::uint32_t value) {
    static const char* digits = "0123456789abcdef";
    std::string out = "0x";
    bool started = false;
    for (int shift = 28; shift >= 0; shift -= 4) {
        const unsigned nibble = (value >> shift) & 0xF;
        if (nibble != 0 || started || shift == 0) {
            out.push_back(digits[nibble]);
            started = true;
        }
    }
    return out;
}

std::uint16_t readU16(const std::uint8_t* data, std::size_t off) {
    return static_cast<std::uint16_t>(data[off]) |
           static_cast<std::uint16_t>(data[off + 1] << 8);
}

std::int32_t readI32(const std::uint8_t* data, std::size_t off) {
    const std::uint32_t value = static_cast<std::uint32_t>(data[off]) |
                                (static_cast<std::uint32_t>(data[off + 1]) << 8) |
                                (static_cast<std::uint32_t>(data[off + 2]) << 16) |
                                (static_cast<std::uint32_t>(data[off + 3]) << 24);
    return static_cast<std::int32_t>(value);
}

} // namespace

KgoDisassembly disassembleKgo(const std::uint8_t* code, std::size_t size) {
    KgoDisassembly result;
    std::size_t offset = 0;

    while (offset < size) {
        if (offset + 2 > size) {
            result.problems.push_back("truncated opcode word at " +
                                      hexValue(static_cast<std::uint32_t>(offset)));
            return result;
        }

        KgoInstruction inst;
        inst.offset = static_cast<std::uint32_t>(offset);
        inst.opcode = readU16(code, offset);

        const KgoOpcode* info = kgoOpcode(inst.opcode);
        if (info == nullptr) {
            result.problems.push_back("undefined opcode " + hexValue(inst.opcode) + " at " +
                                      hexValue(inst.offset));
            return result;
        }

        inst.name = info->name;
        inst.known = true;
        inst.argsKnown = !info->semanticsUnknown;
        inst.args = info->args;
        inst.repush = info->repush;
        inst.size = static_cast<std::uint32_t>(2 + info->operandBytes);

        if (offset + inst.size > size) {
            result.problems.push_back("instruction past end of code at " + hexValue(inst.offset));
            return result;
        }

        if (info->operandBytes == 4) {
            inst.operand = readI32(code, offset + 2);
            if (info->jump) {
                const std::int64_t target = static_cast<std::int64_t>(offset) + inst.operand;
                inst.isJump = true;
                if (target < 0 || target > static_cast<std::int64_t>(size)) {
                    result.problems.push_back("jump out of range at " + hexValue(inst.offset) +
                                              " -> " + std::to_string(target));
                    inst.target = static_cast<std::uint32_t>(size);
                } else {
                    inst.target = static_cast<std::uint32_t>(target);
                }
            }
        }

        result.instructions.push_back(inst);
        offset += inst.size;
    }

    result.complete = offset == size;
    if (!result.complete) {
        result.problems.push_back("decoded " + std::to_string(offset) + " of " +
                                  std::to_string(size) + " bytes");
    }

    // Every jump must land on an instruction boundary (or at the end of the code).
    std::vector<std::uint32_t> starts;
    starts.reserve(result.instructions.size());
    for (const KgoInstruction& inst : result.instructions) {
        starts.push_back(inst.offset);
    }
    for (const KgoInstruction& inst : result.instructions) {
        if (!inst.isJump || inst.target == size) {
            continue;
        }
        if (!std::binary_search(starts.begin(), starts.end(), inst.target)) {
            result.problems.push_back("jump target " + hexValue(inst.target) + " at " +
                                      hexValue(inst.offset) + " is not an instruction boundary");
        }
    }

    return result;
}

} // namespace sr
