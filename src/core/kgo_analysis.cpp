#include "core/kgo_analysis.h"

#include "core/kgo_opcode.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sr {
namespace {

constexpr std::uint16_t kOpPush = 0x01;
constexpr std::uint16_t kOpAvgMsg = 0x40;
constexpr std::uint16_t kOpAvgScene = 0x30;
constexpr std::uint16_t kOpJmpPlus = 0x06;
constexpr std::uint16_t kOpAvgBgm = 0x8A;
constexpr std::uint16_t kOpAvgSe = 0x54;
constexpr std::uint16_t kOpAvgVoice = 0x4B;

std::string hexOffset(std::uint32_t value) {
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

// Truncates by UTF-8 characters (not bytes) so the result stays valid UTF-8.
std::string quote(const std::string& text, std::size_t limit) {
    std::string out = "\"";
    std::size_t chars = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        std::size_t len = 1;
        if ((ch & 0xE0) == 0xC0) {
            len = 2;
        } else if ((ch & 0xF0) == 0xE0) {
            len = 3;
        } else if ((ch & 0xF8) == 0xF0) {
            len = 4;
        }
        if (chars >= limit) {
            out += "...";
            break;
        }
        if (i + len > text.size()) {
            len = text.size() - i;
        }
        out.append(text, i, len);
        i += len;
        ++chars;
    }
    out.push_back('"');
    return out;
}

std::string numberWithWidth(std::int32_t value, int width, const char* suffix) {
    std::string digits = std::to_string(value);
    while (static_cast<int>(digits.size()) < width) {
        digits.insert(digits.begin(), '0');
    }
    return digits + suffix;
}

const KgoSpecialString* findSpecial(const KgoScript& script, std::int32_t offset) {
    for (const KgoSpecialString& entry : script.specialStrings) {
        if (entry.offset == static_cast<std::uint32_t>(offset)) {
            return &entry;
        }
    }
    return nullptr;
}

struct ResolvedNote {
    std::string text;
    std::string symbol;
};

ResolvedNote noteFor(const KgoScript& script, std::uint16_t opcode, std::int32_t value) {
    ResolvedNote out;
    switch (opcode) {
    case kOpAvgMsg: {
        if (value < 1 || static_cast<std::size_t>(value) > script.messages.size()) {
            out.text = "msg[?]";
            return out;
        }
        const std::string& text = script.messages[static_cast<std::size_t>(value) - 1];
        out.text = "msg[" + std::to_string(value) + "] " + quote(text, 40);
        return out;
    }
    case kOpAvgScene: {
        const KgoSpecialString* entry = findSpecial(script, value);
        if (entry == nullptr) {
            out.text = "scene[?] offset=" + std::to_string(value);
            return out;
        }
        out.text = "scene " + quote(entry->text, 40) + " at +" + std::to_string(entry->offset);
        out.symbol = entry->text;
        return out;
    }
    case kOpJmpPlus: {
        const KgoSpecialString* entry = findSpecial(script, value);
        if (entry == nullptr) {
            out.text = "call[?] offset=" + std::to_string(value);
            return out;
        }
        out.text = "call " + entry->text;
        out.symbol = entry->text;
        return out;
    }
    case kOpAvgBgm:
        out.text = numberWithWidth(value, 2, ".bgm");
        return out;
    case kOpAvgSe:
        out.text = numberWithWidth(value, 3, ".wav (se)");
        return out;
    case kOpAvgVoice:
        out.text = numberWithWidth(value, 6, ".wav (voice)");
        return out;
    default:
        return out;
    }
}

} // namespace

KgoAnalysis analyseKgoFunction(const KgoScript& script, const KgoFunction& fn,
                               const std::uint8_t* code) {
    KgoAnalysis analysis;
    const KgoDisassembly dis = disassembleKgo(code, fn.codeSize);
    analysis.complete = dis.complete;
    analysis.problems = dis.problems;

    struct StackValue {
        bool known = false;
        std::int32_t value = 0;
        std::string expr;
    };

    std::vector<StackValue> stack;
    stack.reserve(16);

    auto describe = [](const KgoInstruction& inst, const std::vector<StackValue>& args) {
        auto arg = [&](std::size_t i) {
            return i < args.size() ? args[i].expr : std::string();
        };
        auto known = [&](std::size_t i) {
            return i < args.size() && args[i].known;
        };
        auto index = [&](std::size_t i) {
            return std::to_string(args[i].value);
        };
        auto binary = [&](const char* op) {
            const std::string a = arg(0);
            const std::string b = arg(1);
            if (a.empty() || b.empty()) {
                return std::string();
            }
            return "(" + a + " " + op + " " + b + ")";
        };
        auto reversed = [&](const char* op) {
            const std::string a = arg(0);
            const std::string b = arg(1);
            if (a.empty() || b.empty()) {
                return std::string();
            }
            return "(" + b + " " + op + " " + a + ")";
        };

        switch (inst.opcode) {
        case 0x16:
            return binary("+"); // commutative
        case 0x17:
            return binary("-"); // Arg2 - Arg1
        case 0x18:
            return reversed(">"); // Arg1 > Arg2
        case 0x19:
            return reversed(">=");
        case 0x1A:
            return reversed("<");
        case 0x1B:
            return reversed("<=");
        case 0x1C:
            return reversed("==");
        case 0x1D:
            return reversed("!=");
        case 0x1E:
            return binary("&&"); // commutative
        case 0x1F:
            return binary("||");
        case 0x10: {
            const std::string a = arg(0);
            return a.empty() ? std::string() : "!" + a;
        }
        case 0x21:
            return known(0) ? "flag[" + index(0) + "]" : std::string("flag[?]");
        case 0x23:
            return known(0) ? "flagalt[" + index(0) + "]" : std::string("flagalt[?]");
        case 0x25:
            return known(0) ? "var64[" + index(0) + "]" : std::string("var64[?]");
        case 0x27:
            return known(0) ? "var8[" + index(0) + "]" : std::string("var8[?]");
        case 0x2C:
            return known(0) ? "bit[" + index(0) + "]" : std::string("bit[?]");
        case 0x2D:
            return known(0) ? "var8b[" + index(0) + "]" : std::string("var8b[?]");
        case 0x2E:
            return std::string("global");
        case 0x08:
            return std::string("eval");
        case 0x2B:
            return std::string("assignedEval");
        case 0x29: {
            const std::string a = arg(0);
            return a.empty() ? std::string() : "sign(" + a + ")";
        }
        default:
            return std::string();
        }
    };

    for (const KgoInstruction& inst : dis.instructions) {
        KgoAnalysedInstruction entry;
        entry.inst = inst;
        entry.depth = static_cast<int>(stack.size());

        if (!inst.argsKnown) {
            analysis.unknownSemantics = true;
        }

        if (inst.opcode == kOpPush) {
            StackValue value;
            value.known = true;
            value.value = inst.operand;
            value.expr = "#" + std::to_string(inst.operand);
            entry.expr = value.expr;
            stack.push_back(std::move(value));
            analysis.instructions.push_back(std::move(entry));
            continue;
        }

        std::vector<StackValue> args;
        if (inst.args > 0) {
            const std::size_t count =
                std::min<std::size_t>(static_cast<std::size_t>(inst.args), stack.size());
            if (count < inst.args) {
                analysis.underflow = true;
                analysis.problems.push_back("stack underflow at " + hexOffset(inst.offset) +
                                            " (" + inst.name + ")");
            }
            args.assign(stack.end() - static_cast<std::ptrdiff_t>(count), stack.end());
            stack.erase(stack.end() - static_cast<std::ptrdiff_t>(count), stack.end());
        }

        const std::string pushed = inst.repush > 0 ? describe(inst, args) : std::string();
        for (std::uint8_t i = 0; i < inst.repush; ++i) {
            StackValue value;
            if (i == 0) {
                value.expr = pushed;
            }
            stack.push_back(std::move(value));
        }

        // Arguments are pushed right to left (Arg1 last), so Arg1 is on top of
        // the stack and is the value that gets popped first.
        if (!args.empty() && args.back().known) {
            const ResolvedNote resolved = noteFor(script, inst.opcode, args.back().value);
            entry.note = resolved.text;
            entry.symbol = resolved.symbol;
        }
        entry.expr = pushed;

        // JF jumps when the condition is false, JT when it is true, so the
        // fall-through of a JF keeps the condition and a JT keeps its negation.
        if (inst.opcode == 0x04 || inst.opcode == 0x05) {
            const std::string cond = args.empty() ? std::string() : args.front().expr;
            if (inst.opcode == 0x04) {
                entry.branchTrue = cond;
            } else {
                entry.branchTrue = cond.empty() ? std::string() : "!" + cond;
            }
        }

        analysis.instructions.push_back(std::move(entry));
    }

    if (!stack.empty()) {
        analysis.unbalancedEnd = true;
        if (!analysis.unknownSemantics) {
            analysis.problems.push_back("function ends with " + std::to_string(stack.size()) +
                                        " value(s) on the argument stack");
        }
    }

    for (const KgoInstruction& inst : dis.instructions) {
        if (!inst.isJump || inst.target == fn.codeSize) {
            continue;
        }
        if (std::find(analysis.labels.begin(), analysis.labels.end(), inst.target) ==
            analysis.labels.end()) {
            analysis.labels.push_back(inst.target);
        }
    }
    std::sort(analysis.labels.begin(), analysis.labels.end());

    for (KgoAnalysedInstruction& entry : analysis.instructions) {
        entry.isLabel =
            std::binary_search(analysis.labels.begin(), analysis.labels.end(), entry.inst.offset);
    }

    // The compiler never merges blocks with pending argument stack values: every
    // jump target must be entered with an empty stack. (The jump instruction
    // itself may push/pop arguments, e.g. JF pops its condition.)
    for (const KgoAnalysedInstruction& entry : analysis.instructions) {
        if (!entry.inst.isJump || entry.inst.target == fn.codeSize) {
            continue;
        }
        const auto found = std::find_if(
            analysis.instructions.begin(), analysis.instructions.end(),
            [&](const KgoAnalysedInstruction& candidate) {
                return candidate.inst.offset == entry.inst.target;
            });
        if (found == analysis.instructions.end()) {
            continue; // already reported as "not an instruction boundary"
        }
        if (found->depth != 0) {
            analysis.unbalancedJumpTargets = true;
            analysis.problems.push_back("jump at " + hexOffset(entry.inst.offset) +
                                        " enters " + hexOffset(entry.inst.target) +
                                        " with non-empty argument stack");
        }
    }

    return analysis;
}

} // namespace sr
