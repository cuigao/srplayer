#pragma once

#include "core/kgo.h"
#include "core/kgo_disasm.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr {

// One instruction plus everything the analyser could resolve for it.
struct KgoAnalysedInstruction {
    KgoInstruction inst;
    int depth = 0;           // argument stack depth before the instruction
    std::string note;        // resolved operand, e.g. `msg[12] "..."` or `scene "a02"`
    std::string symbol;      // bare target name for AVGSCENE / JMPPLUS, else empty
    std::string expr;        // expression this instruction pushes, when reconstructable
    std::string branchTrue;  // for JF/JT: condition under which execution falls through
    bool isLabel = false;    // instruction is targeted by a jump
};

struct KgoAnalysis {
    std::vector<KgoAnalysedInstruction> instructions;
    std::vector<std::uint32_t> labels; // jump targets, ascending
    std::vector<std::string> problems;
    bool complete = false;

    // Stack invariants checked while walking the code linearly.
    bool underflow = false;
    bool unbalancedJumpTargets = false;
    bool unbalancedEnd = false;
    // Set when a function uses an opcode whose stack effect is unknown; the
    // stack checks above are then not meaningful for that function.
    bool unknownSemantics = false;
};

// Linear disassembly + argument stack simulation + symbol resolution.
KgoAnalysis analyseKgoFunction(const KgoScript& script, const KgoFunction& fn,
                               const std::uint8_t* code);

} // namespace sr
