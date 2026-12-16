#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::fixture {

// One fixture update frame: the stream position (words), logic delta ticks and
// the retail state used by the fixture recorder. Older fixtures omit state.
struct Frame {
    std::int64_t audio = 0;
    int delta = 0;
    int state = 3;
};

// A buffered DInput event delivered to the update at `index`.
// value 0x80 is key down, 0 is key up.
struct Input {
    int index = 0;
    int dik = 0;
    int value = 0;
};

inline std::vector<Frame> loadFrames(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open fixture frames " + path.string());
    }
    std::vector<Frame> frames;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 3 || fields[0] == "index") {
            continue;
        }
        Frame frame;
        frame.audio = std::stoll(fields[1]);
        frame.delta = std::stoi(fields[2]);
        frame.state = fields.size() >= 4 ? std::stoi(fields[3]) : 3;
        frames.push_back(frame);
    }
    return frames;
}

inline std::vector<Input> loadInputs(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open fixture inputs " + path.string());
    }
    std::vector<Input> inputs;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 3 || fields[0] == "index") {
            continue;
        }
        Input input;
        input.index = std::stoi(fields[0]);
        input.dik = std::stoi(fields[1]);
        input.value = std::stoi(fields[2]);
        if (input.dik >= 0 && input.dik < 0x100) {
            inputs.push_back(input);
        }
    }
    std::sort(inputs.begin(), inputs.end(),
              [](const Input& a, const Input& b) { return a.index < b.index; });
    return inputs;
}

inline int laneForDik(int dik) {
    switch (dik) {
    case 0x1E: return 0;
    case 0x1F: return 1;
    case 0x20: return 2;
    case 0x21: return 3;
    case 0x22: return 8;
    case 0x23: return 9;
    case 0x24: return 4;
    case 0x25: return 5;
    case 0x26: return 6;
    case 0x27: return 7;
    case 0x10: return 10;
    case 0x11: return 11;
    case 0x12: return 12;
    case 0x13: return 13;
    case 0x14: return 18;
    case 0x15: return 19;
    case 0x16: return 14;
    case 0x17: return 15;
    case 0x18: return 16;
    case 0x19: return 17;
    case 0x2C: return 20;
    case 0x2D: return 21;
    case 0x2E: return 22;
    case 0x2F: return 23;
    case 0x30: return 28;
    case 0x31: return 29;
    case 0x32: return 24;
    case 0x33: return 25;
    case 0x34: return 26;
    case 0x35: return 27;
    default: return -1;
    }
}

} // namespace sr::fixture
