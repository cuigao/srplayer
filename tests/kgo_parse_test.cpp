#include "core/kgo.h"
#include "core/kgo_analysis.h"
#include "core/kgo_disasm.h"
#include "core/kgo_opcode.h"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void expectThrows(const std::vector<std::uint8_t>& bytes, const std::string& message) {
    try {
        (void)sr::parseKgo(bytes);
        std::cerr << "FAIL: expected throw: " << message << "\n";
        ++failures;
    } catch (const std::exception&) {
        // expected
    }
}

class Writer {
public:
    void u16(std::uint16_t value) {
        bytes_.push_back(static_cast<std::uint8_t>(value & 0xFF));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    }
    void u32(std::uint32_t value) {
        u16(static_cast<std::uint16_t>(value & 0xFFFF));
        u16(static_cast<std::uint16_t>((value >> 16) & 0xFFFF));
    }
    void text(const std::string& value) {
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }
    void padTo(std::size_t offset) {
        if (bytes_.size() > offset) {
            throw std::runtime_error("writer overrun");
        }
        bytes_.resize(offset, 0);
    }
    void poke32(std::size_t offset, std::uint32_t value) {
        bytes_[offset] = static_cast<std::uint8_t>(value & 0xFF);
        bytes_[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        bytes_[offset + 2] = static_cast<std::uint8_t>((value >> 16) & 0xFF);
        bytes_[offset + 3] = static_cast<std::uint8_t>((value >> 24) & 0xFF);
    }
    const std::vector<std::uint8_t>& bytes() const { return bytes_; }
    std::vector<std::uint8_t>& bytes() { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

// Builds a minimal but complete SR10 script:
//   one scene "s01", one function "Func_s01" with 12 bytes of code,
//   two special strings, two messages.
std::vector<std::uint8_t> buildSample() {
    Writer w;

    // 0x00 fixed header.
    w.text("SR10");
    w.u32(0);       // file size, patched later
    w.u32(1);       // script number
    w.u32(1700000000U);
    w.u32(0x40);    // fixed header size
    w.u32(26);      // scene bytes
    w.u32(1);       // scene count
    w.u32(0x60);    // header size
    w.u32(0x20);    // function data size
    w.u32(1);       // function count
    w.u32(0x80);    // text offset
    w.u32(30);      // text length
    w.u32(2);       // special string count
    w.u32(0xA0);    // text section offset
    w.u32(11);      // text section size
    w.u32(2);       // message count

    // 0x40 scene record.
    w.u16(26);      // record size
    w.u16(1);       // script number
    w.u16(0);
    w.u16(4);       // name alloc
    w.u32(0x1234);  // handle
    w.u16(0);
    w.u16(42);      // scene id
    w.u16(900);     // scene group
    w.u16(0);       // id alt
    w.u16(0);       // extra
    w.text("s01");
    w.padTo(0x60);

    // 0x60 function block.
    w.u32(32);      // block size
    w.u16(10);      // name alloc
    w.u32(12);      // code size
    w.text("Func_s01");  // 8 chars + NUL = 9, padded by name alloc 10
    w.padTo(0x60 + 10 + 10);
    for (int i = 0; i < 12; ++i) {
        w.bytes().push_back(static_cast<std::uint8_t>(i));
    }
    w.padTo(0x80);

    // 0x80 special strings.
    w.u16(8);       // block size
    w.u16(3);       // kind: scene
    w.text("s02");
    w.bytes().push_back(0);
    w.u16(22);      // block size
    w.u16(2);       // kind: function
    w.text("SCR0001::Func_s01");
    w.bytes().push_back(0);
    w.padTo(0xA0);

    // 0xA0 messages.
    w.u16(8);
    w.text("hello");
    w.bytes().push_back(0);
    w.u16(3);
    w.bytes().push_back(0);

    w.poke32(0x04, static_cast<std::uint32_t>(w.bytes().size()));
    return w.bytes();
}

void checkSample(const std::vector<std::uint8_t>& bytes) {
    const sr::KgoScript script = sr::parseKgo(bytes);
    const sr::KgoHeader& h = script.header;

    expect(h.tag == "SR10", "tag");
    expect(h.fileSize == bytes.size(), "file size");
    expect(h.scriptNumber == 1, "script number");
    expect(h.buildTime == 1700000000U, "build time");
    expect(h.headerSize == 0x60, "header size");
    expect(h.textOffset == 0x80, "text offset");
    expect(h.textSectionOffset == 0xA0, "text section offset");

    expect(script.scenes.size() == 1, "scene count");
    if (!script.scenes.empty()) {
        const sr::KgoScene& scene = script.scenes[0];
        expect(scene.name == "s01", "scene name");
        expect(scene.scriptNumber == 1, "scene script number");
        expect(scene.handle == 0x1234, "scene handle");
        expect(scene.sceneId == 42, "scene id");
        expect(scene.sceneGroup == 900, "scene group");
        expect(scene.recordOffset == 0x40, "scene record offset");
    }

    expect(script.functions.size() == 1, "function count");
    if (!script.functions.empty()) {
        const sr::KgoFunction& fn = script.functions[0];
        expect(fn.name == "Func_s01", "function name");
        expect(fn.blockSize == 32, "function block size");
        expect(fn.codeSize == 12, "function code size");
        expect(fn.codeOffset == 0x60 + 10 + 10, "function code offset");
    }

    expect(script.specialStrings.size() == 2, "special string count");
    if (script.specialStrings.size() == 2) {
        expect(script.specialStrings[0].kind == 3, "special kind 0");
        expect(script.specialStrings[0].text == "s02", "special text 0");
        expect(script.specialStrings[1].kind == 2, "special kind 1");
        expect(script.specialStrings[1].text == "SCR0001::Func_s01", "special text 1");
    }

    expect(script.messages.size() == 2, "message count");
    if (script.messages.size() == 2) {
        expect(script.messages[0] == "hello", "message 0");
        expect(script.messages[1].empty(), "message 1 is empty");
    }
}

std::vector<std::uint8_t> buildSceneTable() {
    Writer w;
    w.text("SR10");
    w.u32(26);   // data size
    w.u32(1);    // entry count
    w.u32(0x1111);
    w.u32(0x2222);
    w.u32(0x3333);
    w.u32(0x4444);

    w.u16(26);
    w.u16(1);
    w.u16(0);
    w.u16(4);
    w.u32(0x1234);
    w.u16(0);
    w.u16(42);
    w.u16(900);
    w.u16(0);
    w.u16(0);
    w.text("s01");
    w.bytes().push_back(0);
    return w.bytes();
}

} // namespace

void checkDisassembly() {
    {
        const std::vector<std::uint8_t> code = {
            0x01, 0x00, 0x05, 0x00, 0x00, 0x00, // PUSH 5
            0x40, 0x00,                         // AVGMSG
        };
        const sr::KgoDisassembly dis = sr::disassembleKgo(code.data(), code.size());
        expect(dis.complete && dis.problems.empty(), "disasm: simple complete");
        expect(dis.instructions.size() == 2, "disasm: simple count");
        if (dis.instructions.size() == 2) {
            expect(dis.instructions[0].offset == 0 && dis.instructions[0].size == 6 &&
                       dis.instructions[0].operand == 5,
                   "disasm: push");
            expect(dis.instructions[1].offset == 6 && dis.instructions[1].opcode == 0x40,
                   "disasm: avgmsg");
        }
    }
    {
        const std::vector<std::uint8_t> code = {
            0x03, 0x00, 0x06, 0x00, 0x00, 0x00, // JMP +6 -> 6 (next instruction)
            0x01, 0x00, 0x07, 0x00, 0x00, 0x00, // PUSH 7
        };
        const sr::KgoDisassembly dis = sr::disassembleKgo(code.data(), code.size());
        expect(dis.complete && dis.problems.empty(), "disasm: jump complete");
        expect(!dis.instructions.empty() && dis.instructions[0].isJump, "disasm: jump flag");
        if (!dis.instructions.empty()) {
            expect(dis.instructions[0].target == 6, "disasm: jump target");
        }
    }
    {
        // 0x06 takes its target from the stack in this build: no inline operand.
        const std::vector<std::uint8_t> code = {0x06, 0x00, 0x02, 0x00};
        const sr::KgoDisassembly dis = sr::disassembleKgo(code.data(), code.size());
        expect(dis.complete && dis.problems.empty(), "disasm: jmpplus complete");
        expect(dis.instructions.size() == 2, "disasm: jmpplus + pop");
        if (dis.instructions.size() == 2) {
            expect(dis.instructions[0].size == 2, "disasm: jmpplus has no operand");
            expect(dis.instructions[1].opcode == 0x02, "disasm: pop follows jmpplus");
        }
    }
    {
        const std::vector<std::uint8_t> code = {0x0C, 0x00};
        const sr::KgoDisassembly dis = sr::disassembleKgo(code.data(), code.size());
        expect(!dis.problems.empty(), "disasm: undefined opcode rejected");
    }
    {
        const std::vector<std::uint8_t> code = {0x01, 0x00, 0x05, 0x00};
        const sr::KgoDisassembly dis = sr::disassembleKgo(code.data(), code.size());
        expect(!dis.problems.empty(), "disasm: truncated operand rejected");
    }
}

void checkAnalysis() {
    sr::KgoScript script;
    script.messages = {"hello"};
    script.specialStrings.push_back(sr::KgoSpecialString{3, 0, 8, "s02"});

    sr::KgoFunction fn;
    auto run = [&](const std::vector<std::uint8_t>& code) {
        fn.codeSize = static_cast<std::uint32_t>(code.size());
        return sr::analyseKgoFunction(script, fn, code.data());
    };

    {
        const std::vector<std::uint8_t> code = {
            0x01, 0x00, 0x01, 0x00, 0x00, 0x00, // PUSH 1
            0x40, 0x00,                         // AVGMSG
        };
        const sr::KgoAnalysis analysis = run(code);
        expect(analysis.complete, "analysis: complete");
        expect(!analysis.underflow && !analysis.unbalancedEnd, "analysis: balanced");
        expect(analysis.instructions.size() == 2, "analysis: instruction count");
        if (analysis.instructions.size() == 2) {
            expect(analysis.instructions[1].note == "msg[1] \"hello\"", "analysis: msg note");
        }
    }
    {
        const std::vector<std::uint8_t> code = {
            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, // PUSH 0
            0x30, 0x00,                         // AVGSCENE
        };
        const sr::KgoAnalysis analysis = run(code);
        expect(analysis.complete && !analysis.underflow, "analysis: scene complete");
        if (analysis.instructions.size() == 2) {
            expect(analysis.instructions[1].note.find("\"s02\"") != std::string::npos,
                   "analysis: scene note");
            expect(analysis.instructions[1].symbol == "s02", "analysis: scene symbol");
        }
    }
    {
        // INCVARALT keeps one value on the stack, so the comparison below has
        // both of its arguments.
        const std::vector<std::uint8_t> code = {
            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, // PUSH 0
            0x25, 0x00,                         // INCVARALT
            0x01, 0x00, 0x01, 0x00, 0x00, 0x00, // PUSH 1
            0x18, 0x00,                         // PUSHCMPGT
            0x02, 0x00,                         // POP
        };
        const sr::KgoAnalysis analysis = run(code);
        expect(analysis.complete, "analysis: incref complete");
        expect(!analysis.underflow, "analysis: INCVARALT repushes a value");
        expect(!analysis.unbalancedEnd, "analysis: incref balanced");
    }
    {
        const std::vector<std::uint8_t> code = {0x40, 0x00}; // AVGMSG with empty stack
        const sr::KgoAnalysis analysis = run(code);
        expect(analysis.underflow, "analysis: underflow detected");
    }
}

int main() {
    try {
        const std::vector<std::uint8_t> sample = buildSample();
        checkSample(sample);
        checkDisassembly();
        checkAnalysis();
        const sr::KgoOpcode* jmpplus = sr::kgoOpcode(0x06);
        expect(jmpplus != nullptr && jmpplus->operandBytes == 0,
               "opcode: 0x06 has no inline operand");
        const sr::KgoOpcode* push = sr::kgoOpcode(0x01);
        expect(push != nullptr && push->operandBytes == 4, "opcode: PUSH has 4-byte operand");
        expect(sr::kgoOpcode(0x0C) == nullptr, "opcode: 0x0C is undefined");
        expect(sr::kgoOpcodeCount() > 100, "opcode: table size");

        // Corruption cases must be rejected rather than silently accepted.
        {
            std::vector<std::uint8_t> bad = sample;
            bad[0] = 'X';
            expectThrows(bad, "bad tag");
        }
        {
            std::vector<std::uint8_t> bad = sample;
            bad[4] = 0;
            bad[5] = 0;
            expectThrows(bad, "file size mismatch");
        }
        {
            std::vector<std::uint8_t> bad = sample;
            bad[0x5A] = 0xFF;  // padding between scene records and header end
            expectThrows(bad, "non-zero scene padding");
        }
        {
            std::vector<std::uint8_t> bad = sample;
            bad[0x10] = 0x34;  // fixed header size 0x34 is not implemented
            expectThrows(bad, "unsupported header size");
        }

        const std::vector<std::uint8_t> tableBytes = buildSceneTable();
        const sr::SceneTable table = sr::parseSceneTable(tableBytes);
        expect(table.tag == "SR10", "table tag");
        expect(table.entryCount == 1, "table entry count");
        expect(table.dataSize == 26, "table data size");
        expect(table.entries.size() == 1, "table entries");
        if (!table.entries.empty()) {
            expect(table.entries[0].name == "s01", "table scene name");
            expect(table.entries[0].sceneId == 42, "table scene id");
        }
    } catch (const std::exception& e) {
        std::cerr << "FAIL: unexpected exception: " << e.what() << "\n";
        ++failures;
    }

    if (failures == 0) {
        std::cout << "srkgo_test: ok\n";
        return 0;
    }
    std::cerr << "srkgo_test: " << failures << " failure(s)\n";
    return 1;
}
