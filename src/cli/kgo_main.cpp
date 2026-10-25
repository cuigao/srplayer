#include "core/hypack.h"
#include "core/json.h"
#include "core/kgo.h"
#include "core/kgo_analysis.h"
#include "core/kgo_disasm.h"
#include "core/kgo_opcode.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
namespace {

using sr::HyPack;
using sr::KgoFunction;
using sr::KgoScene;
using sr::KgoScript;
using sr::SceneTable;

void printUsage() {
    std::cout
        << "srkgo - Symphonic Rain .kgo script tool\n\n"
        << "usage:\n"
        << "  srkgo info     <script.kgo|pak> [entry]\n"
        << "  srkgo strings  <script.kgo|pak> [entry] [--limit N]\n"
        << "  srkgo sym      <script.kgo|pak> [entry]\n"
        << "  srkgo disasm   <script.kgo|pak> [entry] [--func N] [--limit N]\n"
        << "  srkgo dump-json <script.kgo|pak> [entry]\n"
        << "  srkgo opcodes  <pak>\n"
        << "  srkgo graph    <pak> [entry] [--from <scene>] [--dot]\n"
        << "  srkgo scenetbl <Scene.tbl|pak> [entry]\n"
        << "  srkgo verify   <pak> [--limit N]\n"
        << "\noptions:\n"
        << "  -o, --out <file>   write UTF-8 output to a file instead of stdout\n"
        << "  --limit <count>    cap listed strings / entries\n";
}

std::string hexValue(std::uint32_t value) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "0x%x", value);
    return buffer;
}

std::string formatTime(std::uint32_t unixTime) {
    std::time_t raw = static_cast<std::time_t>(unixTime);
    std::tm tmValue{};
#ifdef _WIN32
    if (gmtime_s(&tmValue, &raw) != 0) {
        return "?";
    }
#else
    if (gmtime_r(&raw, &tmValue) == nullptr) {
        return "?";
    }
#endif
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  tmValue.tm_year + 1900, tmValue.tm_mon + 1, tmValue.tm_mday,
                  tmValue.tm_hour, tmValue.tm_min, tmValue.tm_sec);
    return buffer;
}

bool looksLikePak(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open " + path.string());
    }
    char magic[6] = {};
    in.read(magic, sizeof(magic));
    return in.gcount() == 6 && std::string(magic, 6) == "HyPack";
}

struct Loaded {
    std::string label;
    KgoScript script;
    std::vector<std::uint8_t> bytes;
};

Loaded loadScript(const std::filesystem::path& path, const std::string& entry) {
    Loaded loaded;
    if (looksLikePak(path)) {
        if (entry.empty()) {
            throw std::runtime_error("entry name required when reading from " + path.string());
        }
        const HyPack pack = HyPack::open(path);
        loaded.bytes = pack.read(entry);
        loaded.script = sr::parseKgo(loaded.bytes);
        loaded.label = entry;
    } else {
        if (!entry.empty()) {
            throw std::runtime_error("entry name is only valid with a pak path");
        }
        loaded.script = sr::loadKgoFile(path);
        // Re-read the raw bytes: functions store absolute file offsets.
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) {
            throw std::runtime_error("cannot open " + path.string());
        }
        const auto size = static_cast<std::size_t>(in.tellg());
        in.seekg(0, std::ios::beg);
        loaded.bytes.resize(size);
        if (size != 0 &&
            !in.read(reinterpret_cast<char*>(loaded.bytes.data()), static_cast<std::streamsize>(size))) {
            throw std::runtime_error("cannot read " + path.string());
        }
        loaded.label = path.filename().string();
    }
    return loaded;
}

void printScene(std::ostream& out, std::size_t index, const KgoScene& scene) {
    out << "  [" << index << "] " << scene.name
        << " script=" << scene.scriptNumber
        << " handle=" << hexValue(scene.handle)
        << " id=" << scene.sceneId
        << " group=" << scene.sceneGroup
        << " alt=" << scene.sceneIdAlt
        << " extra=" << scene.sceneExtra << '\n';
}

void printFunction(std::ostream& out, std::size_t index, const KgoFunction& fn) {
    out << "  [" << index << "] " << fn.name
        << " block=" << hexValue(fn.blockOffset)
        << " size=" << fn.blockSize
        << " code=" << hexValue(fn.codeOffset)
        << " bytes=" << fn.codeSize << '\n';
}

void infoCommand(std::ostream& out, const Loaded& loaded) {
    const sr::KgoHeader& h = loaded.script.header;
    out << "file        " << loaded.label << '\n'
        << "tag         " << h.tag << '\n'
        << "file size   " << h.fileSize << '\n'
        << "script      " << h.scriptNumber << '\n'
        << "build time  " << formatTime(h.buildTime) << " (" << h.buildTime << ")\n"
        << "header      fixed=0x" << std::hex << h.fixedHeaderSize << std::dec
        << " size=0x" << std::hex << h.headerSize << std::dec << '\n'
        << "scenes      " << h.sceneCount << " (" << h.sceneBytes << " bytes)\n"
        << "functions   " << h.functionCount << " (" << h.functionDataSize << " bytes)\n"
        << "special     " << h.specialStringCount << " ("
        << h.textLength << " bytes at " << hexValue(h.textOffset) << ")\n"
        << "messages    " << h.messageCount << " ("
        << h.textSectionSize << " bytes at " << hexValue(h.textSectionOffset) << ")\n";

    out << "\nscenes:\n";
    for (std::size_t i = 0; i < loaded.script.scenes.size(); ++i) {
        printScene(out, i, loaded.script.scenes[i]);
    }
    out << "functions:\n";
    for (std::size_t i = 0; i < loaded.script.functions.size(); ++i) {
        printFunction(out, i, loaded.script.functions[i]);
    }
}

void stringsCommand(std::ostream& out, const Loaded& loaded, long limit) {
    const KgoScript& script = loaded.script;
    out << "# special strings\n";
    long shown = 0;
    for (std::size_t i = 0; i < script.specialStrings.size(); ++i) {
        if (limit >= 0 && shown >= limit) {
            out << "... " << (script.specialStrings.size() - i) << " more\n";
            break;
        }
        const auto& entry = script.specialStrings[i];
        out << "special[" << i << "]\t" << sr::kgoSpecialKindName(entry.kind)
            << "\t" << entry.text << '\n';
        ++shown;
    }

    out << "# messages\n";
    shown = 0;
    for (std::size_t i = 0; i < script.messages.size(); ++i) {
        if (limit >= 0 && shown >= limit) {
            out << "... " << (script.messages.size() - i) << " more\n";
            break;
        }
        out << "msg[" << (i + 1) << "]\t" << script.messages[i] << '\n';
        ++shown;
    }
}

void symCommand(std::ostream& out, const Loaded& loaded) {
    const KgoScript& script = loaded.script;
    out << "script\t" << script.header.scriptNumber << '\n';
    for (const auto& scene : script.scenes) {
        out << "scene\t" << scene.name << '\n';
    }
    for (const auto& fn : script.functions) {
        out << "function\t" << fn.name << '\n';
    }
    for (const auto& entry : script.specialStrings) {
        switch (entry.kind) {
        case 2:
            out << "ref-func\t" << entry.text << '\n';
            break;
        case 3:
            out << "ref-scene\t" << entry.text << '\n';
            break;
        default:
            out << "ref-unknown\t" << entry.kind << '\t' << entry.text << '\n';
            break;
        }
    }
}

std::string bytesHex(const std::vector<std::uint8_t>& bytes, std::uint32_t offset,
                     std::uint32_t size) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(static_cast<std::size_t>(size) * 3);
    for (std::uint32_t i = 0; i < size; ++i) {
        const std::uint8_t value = bytes[offset + i];
        if (i != 0) {
            out.push_back(' ');
        }
        out.push_back(digits[value >> 4]);
        out.push_back(digits[value & 0xF]);
    }
    return out;
}

void disasmCommand(std::ostream& out, const Loaded& loaded, long onlyFunction, long limit) {
    const KgoScript& script = loaded.script;
    out << "file        " << loaded.label << '\n'
        << "script      " << script.header.scriptNumber << '\n'
        << "functions   " << script.functions.size() << '\n';

    for (std::size_t fi = 0; fi < script.functions.size(); ++fi) {
        if (onlyFunction >= 0 && static_cast<std::size_t>(onlyFunction) != fi) {
            continue;
        }
        const KgoFunction& fn = script.functions[fi];
        const sr::KgoAnalysis analysis =
            sr::analyseKgoFunction(script, fn, loaded.bytes.data() + fn.codeOffset);

        out << "\nfunction [" << fi << "] " << fn.name
            << "  code=" << hexValue(fn.codeOffset)
            << " size=" << fn.codeSize
            << " instructions=" << analysis.instructions.size()
            << (analysis.complete ? " complete" : " INCOMPLETE")
            << " labels=" << analysis.labels.size() << '\n';

        long shown = 0;
        for (const sr::KgoAnalysedInstruction& entry : analysis.instructions) {
            if (limit >= 0 && shown >= limit) {
                out << "  ... " << (analysis.instructions.size() - static_cast<std::size_t>(shown))
                    << " more\n";
                break;
            }
            const sr::KgoInstruction& inst = entry.inst;
            if (entry.isLabel) {
                out << "L" << inst.offset << ":\n";
            }
            out << "  " << inst.offset << '\t'
                << bytesHex(loaded.bytes, fn.codeOffset + inst.offset, inst.size) << '\t'
                << inst.name;
            if (inst.isJump) {
                out << "\t@" << inst.operand << " -> " << inst.target;
            } else if (inst.size > 2) {
                out << "\t#" << inst.operand;
            }
            if (!entry.note.empty()) {
                out << "\t; " << entry.note;
            }
            if (!entry.branchTrue.empty()) {
                out << "\t; fallthrough if " << entry.branchTrue;
            }
            out << '\n';
            ++shown;
        }
        for (const std::string& problem : analysis.problems) {
            out << "  FAIL " << problem << '\n';
        }
    }
}

void dumpJsonCommand(std::ostream& out, const Loaded& loaded) {
    using sr::json::Value;
    const KgoScript& script = loaded.script;
    const sr::KgoHeader& h = script.header;

    Value root = Value::makeObject();
    root["format"] = Value::makeString("srkgo/v1");

    Value header = Value::makeObject();
    header["tag"] = Value::makeString(h.tag);
    header["fileSize"] = Value::makeNumber(h.fileSize);
    header["scriptNumber"] = Value::makeNumber(h.scriptNumber);
    header["buildTime"] = Value::makeNumber(h.buildTime);
    header["buildTimeIso"] = Value::makeString(formatTime(h.buildTime));
    header["headerSize"] = Value::makeNumber(h.headerSize);
    header["functionDataSize"] = Value::makeNumber(h.functionDataSize);
    header["specialStringCount"] = Value::makeNumber(h.specialStringCount);
    header["messageCount"] = Value::makeNumber(h.messageCount);
    root["header"] = header;

    Value scenes = Value::makeArray();
    for (const KgoScene& scene : script.scenes) {
        Value item = Value::makeObject();
        item["name"] = Value::makeString(scene.name);
        item["scriptNumber"] = Value::makeNumber(scene.scriptNumber);
        item["handle"] = Value::makeNumber(scene.handle);
        item["sceneId"] = Value::makeNumber(scene.sceneId);
        item["sceneGroup"] = Value::makeNumber(scene.sceneGroup);
        item["sceneIdAlt"] = Value::makeNumber(scene.sceneIdAlt);
        item["sceneExtra"] = Value::makeNumber(scene.sceneExtra);
        scenes.array.push_back(std::move(item));
    }
    root["scenes"] = scenes;

    Value specials = Value::makeArray();
    for (const sr::KgoSpecialString& entry : script.specialStrings) {
        Value item = Value::makeObject();
        item["kind"] = Value::makeNumber(entry.kind);
        item["kindName"] = Value::makeString(sr::kgoSpecialKindName(entry.kind));
        item["offset"] = Value::makeNumber(entry.offset);
        item["text"] = Value::makeString(entry.text);
        specials.array.push_back(std::move(item));
    }
    root["specialStrings"] = specials;

    Value messages = Value::makeArray();
    for (std::size_t i = 0; i < script.messages.size(); ++i) {
        Value item = Value::makeObject();
        item["index"] = Value::makeNumber(static_cast<double>(i + 1));
        item["text"] = Value::makeString(script.messages[i]);
        messages.array.push_back(std::move(item));
    }
    root["messages"] = messages;

    Value functions = Value::makeArray();
    for (const KgoFunction& fn : script.functions) {
        const sr::KgoAnalysis analysis =
            sr::analyseKgoFunction(script, fn, loaded.bytes.data() + fn.codeOffset);

        Value item = Value::makeObject();
        item["name"] = Value::makeString(fn.name);
        item["codeOffset"] = Value::makeNumber(fn.codeOffset);
        item["codeSize"] = Value::makeNumber(fn.codeSize);
        item["blockSize"] = Value::makeNumber(fn.blockSize);
        item["instructionCount"] = Value::makeNumber(
            static_cast<double>(analysis.instructions.size()));
        item["complete"] = Value::makeBool(analysis.complete);

        Value labels = Value::makeArray();
        for (std::uint32_t label : analysis.labels) {
            labels.array.push_back(Value::makeNumber(label));
        }
        item["jumpTargets"] = labels;

        Value problems = Value::makeArray();
        for (const std::string& problem : analysis.problems) {
            problems.array.push_back(Value::makeString(problem));
        }
        item["problems"] = problems;

        Value instructions = Value::makeArray();
        for (const sr::KgoAnalysedInstruction& entry : analysis.instructions) {
            const sr::KgoInstruction& inst = entry.inst;
            Value ins = Value::makeObject();
            ins["offset"] = Value::makeNumber(inst.offset);
            ins["size"] = Value::makeNumber(inst.size);
            ins["opcode"] = Value::makeNumber(inst.opcode);
            ins["name"] = Value::makeString(inst.name);
            ins["args"] = Value::makeNumber(inst.args);
            ins["repush"] = Value::makeNumber(inst.repush);
            ins["depth"] = Value::makeNumber(entry.depth);
            if (inst.size > 2) {
                ins["operand"] = Value::makeNumber(inst.operand);
            }
            if (inst.isJump) {
                ins["target"] = Value::makeNumber(inst.target);
            }
            if (entry.isLabel) {
                ins["label"] = Value::makeBool(true);
            }
            if (!entry.note.empty()) {
                ins["note"] = Value::makeString(entry.note);
            }
            instructions.array.push_back(std::move(ins));
        }
        item["instructions"] = instructions;
        functions.array.push_back(std::move(item));
    }
    root["functions"] = functions;

    out << root.dump(2) << '\n';
}

int opcodeStatsCommand(std::ostream& out, const std::filesystem::path& pakPath) {
    const HyPack pack = HyPack::open(pakPath);
    std::map<std::uint16_t, std::size_t> counts;
    std::size_t blocks = 0;
    std::size_t instructions = 0;

    for (const auto& entry : pack.entries()) {
        const bool isKgo = entry.name.size() > 4 &&
                           entry.name.compare(entry.name.size() - 4, 4, ".kgo") == 0;
        if (!isKgo) {
            continue;
        }
        std::vector<std::uint8_t> bytes;
        try {
            bytes = pack.read(entry.name);
        } catch (const std::exception&) {
            continue;
        }
        KgoScript script;
        try {
            script = sr::parseKgo(bytes);
        } catch (const std::exception&) {
            continue;
        }
        for (const KgoFunction& fn : script.functions) {
            const sr::KgoDisassembly dis =
                sr::disassembleKgo(bytes.data() + fn.codeOffset, fn.codeSize);
            if (!dis.complete || !dis.problems.empty()) {
                continue;
            }
            ++blocks;
            for (const sr::KgoInstruction& inst : dis.instructions) {
                ++counts[inst.opcode];
                ++instructions;
            }
        }
    }

    out << "blocks        " << blocks << '\n'
        << "instructions  " << instructions << '\n'
        << "distinct      " << counts.size() << '\n'
        << "code\tname\targs\trepush\toperand\tcount\n";

    for (std::size_t i = 0; i < sr::kgoOpcodeCount(); ++i) {
        const sr::KgoOpcode& op = sr::kgoOpcodeTable()[i];
        const auto it = counts.find(op.code);
        const std::size_t count = it == counts.end() ? 0 : it->second;
        out << hexValue(op.code) << '\t' << op.name << '\t' << static_cast<int>(op.args) << '\t'
            << static_cast<int>(op.repush) << '\t' << static_cast<int>(op.operandBytes) << '\t'
            << count << '\n';
    }
    for (const auto& [code, count] : counts) {
        if (sr::kgoOpcode(code) == nullptr) {
            out << hexValue(code) << "\tUNDEFINED\t0\t0\t0\t" << count << '\n';
        }
    }
    return 0;
}

int graphCommand(std::ostream& out, const std::filesystem::path& pakPath, const std::string& onlyEntry,
                 const std::string& fromScene, bool dotFormat) {
    const HyPack pack = HyPack::open(pakPath);

    struct Edge {
        std::string from;
        std::string to;
        std::string kind;
        std::string guard;
    };
    std::vector<Edge> edges;
    std::map<std::string, std::string> sceneOwner; // scene -> function

    auto functionForScene = [](const std::string& scene, const std::vector<std::string>& functions) {
        std::string base = scene;
        const std::size_t pos = base.find_last_of('_');
        if (pos != std::string::npos && pos + 1 < base.size()) {
            bool digits = true;
            for (std::size_t i = pos + 1; i < base.size(); ++i) {
                if (base[i] < '0' || base[i] > '9') {
                    digits = false;
                    break;
                }
            }
            if (digits) {
                base = base.substr(0, pos);
            }
        }
        const std::string wanted = "Func_" + base;
        for (const std::string& name : functions) {
            if (name == wanted) {
                return name;
            }
        }
        return functions.empty() ? std::string() : functions.front();
    };

    for (const auto& entry : pack.entries()) {
        const bool isKgo = entry.name.size() > 4 &&
                           entry.name.compare(entry.name.size() - 4, 4, ".kgo") == 0;
        if (!isKgo || (!onlyEntry.empty() && entry.name != onlyEntry)) {
            continue;
        }
        std::vector<std::uint8_t> bytes;
        KgoScript script;
        try {
            bytes = pack.read(entry.name);
            script = sr::parseKgo(bytes);
        } catch (const std::exception&) {
            continue;
        }

        std::vector<std::string> functionNames;
        for (const KgoFunction& fn : script.functions) {
            functionNames.push_back(fn.name);
        }

        for (const KgoScene& scene : script.scenes) {
            sceneOwner[scene.name] = functionForScene(scene.name, functionNames);
        }

        for (const KgoFunction& fn : script.functions) {
            std::vector<std::string> sources;
            for (const KgoScene& scene : script.scenes) {
                if (sceneOwner[scene.name] == fn.name) {
                    sources.push_back(scene.name);
                }
            }
            if (sources.empty()) {
                sources.push_back(fn.name);
            }

            const sr::KgoAnalysis analysis =
                sr::analyseKgoFunction(script, fn, bytes.data() + fn.codeOffset);

            auto guardFor = [&analysis](std::uint32_t offset) {
                std::uint32_t blockStart = 0;
                for (std::uint32_t label : analysis.labels) {
                    if (label <= offset) {
                        blockStart = label;
                    } else {
                        break;
                    }
                }

                std::vector<std::string> entryTerms; // alternatives: block entered by a jump
                std::vector<std::string> innerTerms; // must hold inside the block

                auto text = [](const std::string& condition, bool negate) {
                    if (condition.empty()) {
                        return std::string("?");
                    }
                    return negate ? "!" + condition : condition;
                };

                for (const sr::KgoAnalysedInstruction& other : analysis.instructions) {
                    const std::uint16_t op = other.inst.opcode;
                    if (op != 0x04 && op != 0x05) {
                        continue;
                    }
                    if (blockStart != 0 && other.inst.target == blockStart) {
                        // Entered by taking the jump: the fall-through condition
                        // does not hold on this path.
                        entryTerms.push_back(text(other.branchTrue, true));
                    } else if (other.inst.offset < offset && other.inst.offset >= blockStart &&
                               other.inst.target > offset) {
                        // A forward jump skipping over this instruction: it only
                        // runs when the fall-through branch is taken.
                        innerTerms.push_back(text(other.branchTrue, false));
                    }
                }

                std::string guard;
                if (entryTerms.size() == 1) {
                    guard = entryTerms.front();
                } else if (entryTerms.size() > 1) {
                    guard = "(";
                    for (std::size_t i = 0; i < entryTerms.size(); ++i) {
                        if (i != 0) {
                            guard += " || ";
                        }
                        guard += entryTerms[i];
                    }
                    guard += ")";
                }
                for (const std::string& term : innerTerms) {
                    if (!guard.empty()) {
                        guard += " && ";
                    }
                    guard += term;
                }
                return guard;
            };

            for (const sr::KgoAnalysedInstruction& ins : analysis.instructions) {
                if (ins.symbol.empty()) {
                    continue;
                }
                std::string kind;
                if (ins.inst.opcode == 0x30) {
                    kind = "goto";
                } else if (ins.inst.opcode == 0x06) {
                    kind = "call";
                } else {
                    continue;
                }
                const std::string guard = guardFor(ins.inst.offset);
                for (const std::string& source : sources) {
                    edges.push_back(Edge{source, ins.symbol, kind, guard});
                }
            }
        }
    }

    // Optional reachability filter.
    if (!fromScene.empty()) {
        std::vector<std::string> queue{fromScene};
        std::map<std::string, bool> seen{{fromScene, true}};
        std::vector<Edge> kept;
        for (std::size_t i = 0; i < queue.size(); ++i) {
            for (const Edge& edge : edges) {
                if (edge.from != queue[i]) {
                    continue;
                }
                kept.push_back(edge);
                if (!seen[edge.to]) {
                    seen[edge.to] = true;
                    queue.push_back(edge.to);
                }
            }
        }
        edges = kept;
    }

    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
        if (a.from != b.from) return a.from < b.from;
        if (a.to != b.to) return a.to < b.to;
        if (a.kind != b.kind) return a.kind < b.kind;
        return a.guard < b.guard;
    });
    edges.erase(std::unique(edges.begin(), edges.end(),
                            [](const Edge& a, const Edge& b) {
                                return a.from == b.from && a.to == b.to && a.kind == b.kind &&
                                       a.guard == b.guard;
                            }),
                edges.end());

    if (dotFormat) {
        out << "digraph kgo {\n  rankdir=LR;\n  node [shape=box, fontname=\"Consolas\"];\n";
        for (const Edge& edge : edges) {
            out << "  \"" << edge.from << "\" -> \"" << edge.to << "\"";
            std::string label = edge.kind;
            if (!edge.guard.empty()) {
                label += ": " + edge.guard;
            }
            if (edge.kind != "goto" || !edge.guard.empty()) {
                out << " [label=\"" << label << "\"";
                if (edge.kind != "goto") {
                    out << ", style=dashed";
                }
                out << "]";
            }
            out << ";\n";
        }
        out << "}\n";
        return 0;
    }

    out << "# from\tkind\tto\tguard\n";
    for (const Edge& edge : edges) {
        out << edge.from << '\t' << edge.kind << '\t' << edge.to << '\t' << edge.guard << '\n';
    }
    out << "# edges " << edges.size() << '\n';
    return 0;
}

void scenetableCommand(std::ostream& out, const SceneTable& table, const std::string& label,
                       long limit) {
    out << "file        " << label << '\n'
        << "tag         " << table.tag << '\n'
        << "data size   " << table.dataSize << '\n'
        << "entries     " << table.entryCount << '\n'
        << "unknown      ";
    for (std::uint32_t value : table.unknown) {
        out << hexValue(value) << ' ';
    }
    out << '\n';

    long shown = 0;
    for (std::size_t i = 0; i < table.entries.size(); ++i) {
        if (limit >= 0 && shown >= limit) {
            out << "... " << (table.entries.size() - i) << " more\n";
            break;
        }
        printScene(out, i, table.entries[i]);
        ++shown;
    }
}

int verifyCommand(std::ostream& out, const std::filesystem::path& pakPath, long limit) {
    const HyPack pack = HyPack::open(pakPath);
    std::vector<std::string> errors;
    std::vector<KgoScript> scripts;

    std::size_t totalScenes = 0;
    std::size_t totalSpecial = 0;
    std::size_t totalMessages = 0;
    std::size_t totalInstructions = 0;
    std::size_t totalNop = 0;
    std::size_t stackUnderflows = 0;
    std::size_t jumpStackProblems = 0;
    std::size_t endStackProblems = 0;
    std::size_t parsed = 0;
    std::size_t parseFailures = 0;

    bool hasSceneTable = false;
    SceneTable sceneTable;

    for (const auto& entry : pack.entries()) {
        const bool isKgo = entry.name.size() > 4 &&
                           entry.name.compare(entry.name.size() - 4, 4, ".kgo") == 0;
        if (!isKgo) {
            continue;
        }
        try {
            const std::vector<std::uint8_t> bytes = pack.read(entry.name);
            KgoScript script = sr::parseKgo(bytes);
            totalScenes += script.scenes.size();
            totalSpecial += script.specialStrings.size();
            totalMessages += script.messages.size();
            ++parsed;

            for (const KgoFunction& fn : script.functions) {
                const sr::KgoAnalysis analysis =
                    sr::analyseKgoFunction(script, fn, bytes.data() + fn.codeOffset);
                totalInstructions += analysis.instructions.size();
                for (const sr::KgoAnalysedInstruction& decoded : analysis.instructions) {
                    if (decoded.inst.opcode == 0) {
                        ++totalNop;
                    }
                }
                if (analysis.underflow) {
                    ++stackUnderflows;
                }
                if (analysis.unbalancedJumpTargets) {
                    ++jumpStackProblems;
                }
                if (analysis.unbalancedEnd) {
                    ++endStackProblems;
                }
                for (const std::string& problem : analysis.problems) {
                    if (errors.size() < 10) {
                        errors.push_back(entry.name + " " + fn.name + ": " + problem);
                    }
                    ++parseFailures;
                }
            }

            scripts.push_back(std::move(script));
        } catch (const std::exception& e) {
            errors.push_back(entry.name + ": " + e.what());
            ++parseFailures;
        }
    }

    if (pack.find("Scene.tbl") != nullptr) {
        hasSceneTable = true;
        try {
            sceneTable = sr::loadSceneTableEntry(pack, "Scene.tbl");
        } catch (const std::exception& e) {
            errors.push_back(std::string("Scene.tbl: ") + e.what());
            hasSceneTable = false;
        }
    }

    std::size_t tableMatches = 0;
    if (hasSceneTable && parseFailures == 0) {
        if (sceneTable.entries.size() != totalScenes) {
            errors.push_back("Scene.tbl entry count " + std::to_string(sceneTable.entries.size()) +
                             " != script scene count " + std::to_string(totalScenes));
        } else {
            std::vector<std::size_t> order(scripts.size());
            for (std::size_t i = 0; i < order.size(); ++i) {
                order[i] = i;
            }
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                return scripts[a].header.scriptNumber < scripts[b].header.scriptNumber;
            });
            std::size_t index = 0;
            for (std::size_t i : order) {
                for (const auto& scene : scripts[i].scenes) {
                    const KgoScene& ref = sceneTable.entries[index];
                    const bool same = scene.name == ref.name &&
                                      scene.scriptNumber == ref.scriptNumber &&
                                      scene.handle == ref.handle &&
                                      scene.sceneId == ref.sceneId &&
                                      scene.sceneGroup == ref.sceneGroup &&
                                      scene.sceneIdAlt == ref.sceneIdAlt &&
                                      scene.sceneExtra == ref.sceneExtra;
                    if (!same) {
                        if (errors.size() < 10) {
                            errors.push_back("Scene.tbl[" + std::to_string(index) +
                                             "] mismatch for " + scene.name);
                        }
                    } else {
                        ++tableMatches;
                    }
                    ++index;
                }
            }
        }
    }

    out << "pak          " << pakPath.string() << '\n'
        << "entries      " << pack.entries().size() << '\n'
        << "scripts      " << parsed << '\n'
        << "scenes       " << totalScenes << '\n'
        << "special      " << totalSpecial << '\n'
        << "messages     " << totalMessages << '\n'
        << "instructions " << totalInstructions << '\n'
        << "nop          " << totalNop << '\n'
        << "underflow    " << stackUnderflows << '\n'
        << "jump stack   " << jumpStackProblems << '\n'
        << "end stack    " << endStackProblems << '\n'
        << "scene.tbl    " << (hasSceneTable ? sceneTable.entries.size() : 0)
        << (hasSceneTable ? " entries" : " absent") << '\n'
        << "tbl matches  " << tableMatches << '\n';

    if (limit >= 0 && errors.size() > static_cast<std::size_t>(limit)) {
        errors.resize(static_cast<std::size_t>(limit));
    }
    for (const auto& error : errors) {
        out << "FAIL " << error << '\n';
    }
    out << "errors       " << errors.size() << '\n';
    return errors.empty() ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            printUsage();
            return 1;
        }

        const std::string command = argv[1];
        std::string path;
        std::string entry;
        std::string outPath;
        std::string fromScene;
        long limit = -1;
        long onlyFunction = -1;
        bool dotFormat = false;

        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "-o" || arg == "--out") {
                if (i + 1 >= argc) {
                    throw std::runtime_error(arg + " requires a file name");
                }
                outPath = argv[++i];
            } else if (arg == "--limit") {
                if (i + 1 >= argc) {
                    throw std::runtime_error("--limit requires a number");
                }
                limit = std::stol(argv[++i]);
            } else if (arg == "--from") {
                if (i + 1 >= argc) {
                    throw std::runtime_error("--from requires a scene name");
                }
                fromScene = argv[++i];
            } else if (arg == "--dot") {
                dotFormat = true;
            } else if (arg == "--func") {
                if (i + 1 >= argc) {
                    throw std::runtime_error("--func requires a number");
                }
                onlyFunction = std::stol(argv[++i]);
            } else if (arg.rfind("--", 0) == 0) {
                throw std::runtime_error("unknown option: " + arg);
            } else if (path.empty()) {
                path = arg;
            } else if (entry.empty()) {
                entry = arg;
            } else {
                throw std::runtime_error("unexpected argument: " + arg);
            }
        }

        if (path.empty()) {
            throw std::runtime_error("missing path");
        }

        std::ofstream fileOut;
        if (!outPath.empty()) {
            fileOut.open(outPath, std::ios::binary);
            if (!fileOut) {
                throw std::runtime_error("cannot open output: " + outPath);
            }
        }
        std::ostream& out = outPath.empty() ? std::cout : fileOut;

        if (command == "verify") {
            return verifyCommand(out, path, limit);
        }
        if (command == "opcodes") {
            return opcodeStatsCommand(out, path);
        }
        if (command == "graph") {
            return graphCommand(out, path, entry, fromScene, dotFormat);
        }
        if (command == "scenetbl") {
            SceneTable table;
            std::string label = std::filesystem::path(path).filename().string();
            if (looksLikePak(path)) {
                if (entry.empty()) {
                    throw std::runtime_error("entry name required when reading from a pak");
                }
                const HyPack pak = HyPack::open(path);
                table = sr::loadSceneTableEntry(pak, entry);
                label = entry;
            } else {
                table = sr::loadSceneTableFile(path);
            }
            scenetableCommand(out, table, label, limit);
            return 0;
        }

        const Loaded loaded = loadScript(path, entry);
        if (command == "info") {
            infoCommand(out, loaded);
        } else if (command == "strings") {
            stringsCommand(out, loaded, limit);
        } else if (command == "sym") {
            symCommand(out, loaded);
        } else if (command == "disasm") {
            disasmCommand(out, loaded, onlyFunction, limit);
        } else if (command == "dump-json") {
            dumpJsonCommand(out, loaded);
        } else {
            printUsage();
            return 1;
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
