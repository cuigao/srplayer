#include "core/hypack.h"
#include "core/kgo.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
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
};

Loaded loadScript(const std::filesystem::path& path, const std::string& entry) {
    Loaded loaded;
    if (looksLikePak(path)) {
        if (entry.empty()) {
            throw std::runtime_error("entry name required when reading from " + path.string());
        }
        const HyPack pack = HyPack::open(path);
        loaded.script = sr::loadKgoEntry(pack, entry);
        loaded.label = entry;
    } else {
        if (!entry.empty()) {
            throw std::runtime_error("entry name is only valid with a pak path");
        }
        loaded.script = sr::loadKgoFile(path);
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
    std::vector<std::string> scriptNames;

    std::size_t totalScenes = 0;
    std::size_t totalSpecial = 0;
    std::size_t totalMessages = 0;
    std::size_t parsed = 0;

    bool hasSceneTable = false;
    SceneTable sceneTable;

    for (const auto& entry : pack.entries()) {
        const bool isKgo = entry.name.size() > 4 &&
                           entry.name.compare(entry.name.size() - 4, 4, ".kgo") == 0;
        if (!isKgo) {
            continue;
        }
        try {
            KgoScript script = sr::loadKgoEntry(pack, entry.name);
            totalScenes += script.scenes.size();
            totalSpecial += script.specialStrings.size();
            totalMessages += script.messages.size();
            ++parsed;
            scripts.push_back(std::move(script));
            scriptNames.push_back(entry.name);
        } catch (const std::exception& e) {
            errors.push_back(entry.name + ": " + e.what());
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
    if (hasSceneTable && errors.empty()) {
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
        long limit = -1;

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
