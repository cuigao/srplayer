#include "core/kgo_opcode.h"

#include <cstddef>

namespace sr {
namespace {

// Names, argument counts and Repush values come from the TLWiki .kgo mnemonics
// table (revision 1.0-RC2, 2007-10-09). Inline operand sizes are NOT taken from
// that document: they were re-derived from Script_Cn.pak and verified by
// "every function block decodes to exactly codeSize bytes, every jump lands on
// an instruction boundary, and no NOP is ever emitted" over 258k instructions.
// The set of implemented opcodes is cross-checked against the dispatch tables
// inside SR.exe itself (see specs/11-kgo-mnemonics.md).
constexpr KgoOpcode kTable[] = {
    {0x00, "NOP", 0, 0, 0, false},
    {0x01, "PUSH", 0, 0, 4, false},
    {0x02, "POP", 1, 0, 0, false},
    {0x03, "JMP", 0, 0, 4, true},
    {0x04, "JF", 1, 0, 4, true},
    {0x05, "JT", 1, 0, 4, true},
    {0x06, "JMPPLUS", 1, 1, 0, false}, // target comes from the argument stack
    {0x08, "PUSHEVAL", 0, 1, 0, false},
    {0x09, "PUSHSWAPTWO", 2, 2, 0, false},
    {0x0A, "PUSHEVALTWO", 1, 2, 0, false},
    {0x0B, "PUSHSWAPTWOTHREE", 3, 3, 0, false},
    {0x0E, "ENDSCRIPT", 1, 0, 0, false},
    {0x0F, "ENDSCRIPT2", 0, 0, 0, false},
    {0x10, "PUSHNOT", 1, 1, 0, false},
    {0x13, "PUSHMUL", 2, 1, 0, false},
    {0x14, "PUSHIDIVZ", 2, 1, 0, false},
    {0x15, "PUSHIDIV", 2, 1, 0, false},
    {0x16, "PUSHADD", 2, 1, 0, false},
    {0x17, "PUSHSUB", 2, 1, 0, false},
    {0x18, "PUSHCMPGT", 2, 1, 0, false},
    {0x19, "PUSHCMPGE", 2, 1, 0, false},
    {0x1A, "PUSHCMPLT", 2, 1, 0, false},
    {0x1B, "PUSHCMPLE", 2, 1, 0, false},
    {0x1C, "PUSHCMPEQ", 2, 1, 0, false},
    {0x1D, "PUSHCMPNE", 2, 1, 0, false},
    {0x1E, "PUSHAND", 2, 1, 0, false},
    {0x1F, "PUSHOR", 2, 1, 0, false},
    {0x20, "SETFLAGVAR", 2, 0, 0, false},
    {0x21, "PUSHFLAGVAR", 1, 1, 0, false},
    {0x22, "SETFLAGALT", 2, 0, 0, false},
    {0x23, "PUSHFLAGALT", 1, 1, 0, false},
    {0x24, "SETVARALT", 2, 0, 0, false}, // var64[index] = value, index <= 0x3F
    {0x25, "INCVARALT", 1, 1, 0, false}, // actually pushes var64[index] (doc name is wrong)
    {0x26, "DECVARALT", 2, 0, 0, false}, // actually var8[index] = value, index <= 7
    {0x27, "PUSHVARALT", 1, 1, 0, false}, // pushes var8[index]
    {0x28, "OPCODE40", 2, 0, 0, false},
    {0x29, "PUSHSIGNBIT", 1, 1, 0, false},
    {0x2A, "ASSIGNEVAL", 1, 0, 0, false},
    {0x2B, "PUSHASSIGNEDEVAL", 0, 1, 0, false},
    {0x2C, "OP_002C", 1, 1, 0, false}, // pushes flag bit (index <= 0x3F)
    {0x2D, "OP_002D", 1, 1, 0, false}, // pushes var8[index] from a second array
    {0x2E, "OP_002E", 0, 1, 0, false}, // pushes global [0x6D4B50]
    {0x30, "AVGSCENE", 1, 0, 0, false},
    {0x3F, "OP_003F", 0, 0, 0, false, true}, // dispatched by SR.exe, semantics unknown
    {0x40, "AVGMSG", 1, 0, 0, false},
    {0x41, "AVGCRLF", 0, 0, 0, false},
    {0x42, "AVGCLR", 0, 0, 0, false},
    {0x43, "AVGOPEN", 0, 0, 0, false},
    {0x44, "AVGCLOSE", 0, 0, 0, false},
    {0x45, "AVGFORCESPD", 1, 0, 0, false},
    {0x46, "AVGVNMODE", 1, 0, 0, false},
    {0x47, "AVGVNPOS", 2, 0, 0, false},
    {0x48, "AVGPAUSE", 1, 0, 0, false},
    {0x49, "AVGNEXT", 0, 0, 0, false},
    {0x4A, "AVGFORCENOSKIP", 1, 0, 0, false},
    {0x4B, "AVGVOICE", 1, 0, 0, false},
    {0x4C, "AVGVOLUME", 1, 0, 0, false},
    {0x4D, "AVGVOICEPOS", 2, 0, 0, false},
    {0x4E, "UNK_78", 2, 0, 0, false},
    {0x4F, "UNK_79", 1, 0, 0, false},
    {0x50, "UNK_80", 1, 0, 0, false},
    {0x51, "UNK_81", 2, 0, 0, false},
    {0x52, "UNK_82", 1, 0, 0, false},
    {0x53, "UNK_83", 1, 0, 0, false},
    {0x54, "AVGSE", 1, 0, 0, false},
    {0x55, "AVGSESTOP", 0, 0, 0, false},
    {0x56, "AVGSEVOLUME", 1, 0, 0, false},
    {0x57, "AVGSEPOS", 2, 0, 0, false},
    {0x58, "UNK_88", 2, 0, 0, false},
    {0x59, "UNK_89", 1, 0, 0, false},
    {0x5A, "OPCODE90", 1, 0, 0, false},
    {0x5B, "OPCODE91", 2, 0, 0, false},
    {0x5C, "UNK_92", 1, 0, 0, false},
    {0x5D, "UNK_93", 0, 0, 0, false},
    {0x5E, "UNK_94", 0, 0, 0, false},
    {0x5F, "UNK_95", 2, 0, 0, false},
    {0x60, "UNK_96", 1, 0, 0, false},
    {0x61, "AVGFADE", 1, 0, 0, false},
    {0x62, "AVGBGFADE", 2, 0, 0, false},
    {0x63, "AVGFADEWHITE", 1, 0, 0, false},
    {0x64, "AVGFADEBLACK", 1, 0, 0, false},
    {0x65, "AVGCHARONE", 3, 0, 0, false},
    {0x66, "UNK102", 2, 0, 0, false},
    {0x67, "OPCODE103", 0, 0, 0, false},
    {0x68, "UNK104", 0, 0, 0, false},
    {0x69, "OPCODE105", 1, 0, 0, false},
    {0x6A, "OPCODE106", 0, 0, 0, false},
    {0x6B, "OPCODE107", 0, 0, 0, false},
    {0x6C, "AVGPLACE", 1, 0, 0, false},
    {0x6D, "OPCODE109", 1, 0, 0, false},
    {0x6E, "OPCODE110", 0, 1, 0, false},
    {0x6F, "OPCODE111", 0, 1, 0, false},
    {0x70, "OPCODE112", 0, 1, 0, false},
    {0x71, "OPCODE113", 0, 1, 0, false},
    {0x72, "AVGBGFADEINTO", 1, 0, 0, false},
    {0x73, "OPCODE115", 0, 1, 0, false},
    {0x74, "OPCODE116", 0, 1, 0, false},
    {0x75, "OPCODE117", 0, 1, 0, false},
    {0x76, "AVGBGEFFECT", 1, 0, 0, false},
    {0x77, "OPCODE119", 0, 1, 0, false},
    {0x78, "AVGCHOICE", 4, 1, 0, false},
    {0x79, "AVGNOTIFYLOADING", 0, 0, 0, false},
    {0x7A, "OPCODE122", 1, 0, 0, false},
    {0x7B, "OPCODE123", 0, 0, 0, false},
    {0x7C, "AVGSONG", 1, 1, 0, false},
    {0x7D, "OPCODE125", 0, 0, 0, false},
    {0x7E, "OPCODE126", 0, 0, 0, false},
    {0x7F, "OPCODE127", 2, 0, 0, false},
    {0x80, "AVGPLACESELECT", 0, 1, 0, false},
    {0x81, "OPCODE129", 1, 0, 0, false},
    {0x82, "OPCODE130", 1, 0, 0, false},
    {0x83, "OPCODE131", 1, 0, 0, false},
    {0x84, "OPCODE132", 0, 0, 0, false},
    {0x85, "OPCODE133", 0, 0, 0, false},
    {0x86, "UNK134", 1, 0, 0, false},
    {0x87, "AVGMSGPANELVIS", 1, 0, 0, false},
    {0x88, "UNK136", 1, 0, 0, false},
    {0x89, "AVGMSGPANELTWOVIS", 1, 0, 0, false},
    {0x8A, "AVGBGM", 1, 0, 0, false},
    {0x8B, "UNK139", 0, 0, 0, false},
    {0x8C, "UNK140", 1, 0, 0, false},
    {0x8D, "OPCODE141", 0, 0, 0, false},
    {0x8E, "AVGLOOPSE", 1, 0, 0, false},
    {0x8F, "UNK143", 0, 0, 0, false},
    {0x90, "UNK144", 1, 0, 0, false},
    {0x91, "AVGMSGPANELX", 1, 0, 0, false},
    {0x92, "UNK146", 0, 1, 0, false},
    {0x93, "OPCODE147", 1, 0, 0, false},
    {0x94, "OPCODE148", 0, 1, 0, false},
    {0x95, "OPCODE149", 1, 0, 0, false},
    {0x96, "OPCODE150", 1, 0, 0, false},
    {0x97, "OPCODE151", 1, 0, 0, false},
    {0x98, "OPCODE152", 1, 0, 0, false},
    // TLWiki lists 0x99-0xA4 (OPCODE153..164) but SR.exe has no dispatch entry
    // for them: the handler table ends at 0x98. They belong to a later engine.
};

} // namespace

const KgoOpcode* kgoOpcode(std::uint16_t code) {
    for (const KgoOpcode& entry : kTable) {
        if (entry.code == code) {
            return &entry;
        }
    }
    return nullptr;
}

const KgoOpcode* kgoOpcodeTable() {
    return kTable;
}

std::size_t kgoOpcodeCount() {
    return sizeof(kTable) / sizeof(kTable[0]);
}

} // namespace sr
