#include "core/chart.h"
#include "core/hypack.h"
#include "core/songmeta.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

using sr::Chart;
using sr::Difficulty;
using sr::HyPack;

void printUsage() {
    std::cout
        << "srchart - Symphonic Rain archive/chart tool\n\n"
        << "usage:\n"
        << "  srchart list <pak>\n"
        << "  srchart cat <pak> <entry> [out]\n"
        << "  srchart chart <song.pak> [--difficulty hard|normal|easy] [--auto] [--csv <out>]\n"
        << "  srchart manifest <SongDir>\n";
}

void writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot open output: " + path.string());
    }
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    if (!out) {
        throw std::runtime_error("cannot write output: " + path.string());
    }
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot open output: " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        throw std::runtime_error("cannot write output: " + path.string());
    }
}

void listArchive(const std::filesystem::path& path) {
    const HyPack pack = HyPack::open(path);
    for (const auto& entry : pack.entries()) {
        std::cout << entry.name << '\t'
                  << entry.size << '\t'
                  << entry.unpackedSize << '\t'
                  << static_cast<int>(entry.compression) << '\n';
    }
}

void catEntry(const std::filesystem::path& pakPath, const std::string& name,
              const std::filesystem::path* outPath) {
    const HyPack pack = HyPack::open(pakPath);
    const auto data = pack.read(name);
    if (outPath != nullptr) {
        writeFile(*outPath, data);
        std::cerr << "wrote " << data.size() << " bytes to " << outPath->string() << '\n';
        return;
    }
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::cout.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

void chartCommand(const std::filesystem::path& pakPath, Difficulty difficulty, bool autoMode,
                  const std::filesystem::path* csvPath) {
    const HyPack pack = HyPack::open(pakPath);
    const auto bytes = pack.read("song.txt");
    Chart chart = sr::parseChart(bytes, difficulty, autoMode);

    const auto keyPak = pakPath.parent_path() / "Key.pak";
    if (std::filesystem::exists(keyPak)) {
        const auto samples = sr::SampleTable::fromHyPack(keyPak);
        (void)sr::resolveSamples(chart, samples);
    }

    std::cout << "pak=" << pakPath.string() << '\n' << sr::chartSummary(chart);
    if (csvPath != nullptr) {
        writeFile(*csvPath, sr::chartToCsv(chart));
        std::cerr << "wrote chart CSV to " << csvPath->string() << '\n';
    }
}

void manifestCommand(const std::filesystem::path& songDir) {
    if (!std::filesystem::is_directory(songDir)) {
        throw std::runtime_error("not a directory: " + songDir.string());
    }

    std::vector<std::filesystem::path> dirs;
    for (const auto& entry : std::filesystem::directory_iterator(songDir)) {
        if (entry.is_directory()) {
            dirs.push_back(entry.path());
        }
    }
    std::sort(dirs.begin(), dirs.end());

    std::size_t playable = 0;
    std::size_t eventOnly = 0;
    for (const auto& dir : dirs) {
        const auto songPak = dir / "Song.pak";
        const bool hasSong = std::filesystem::exists(songPak);
        bool hasChart = false;
        std::size_t notes = 0;
        std::size_t missing = 0;
        std::size_t sampleCount = 0;
        std::string code;
        std::string title;
        if (hasSong) {
            try {
                const sr::SongAssets assets = sr::loadSongAssets(dir, "EN");
                code = assets.id.code;
                title = assets.id.title("EN");
                sampleCount = assets.samples.size();

                const HyPack pack = HyPack::open(songPak);
                if (pack.find("song.txt") != nullptr) {
                    hasChart = true;
                    Chart chart = sr::parseChart(pack.read("song.txt"), Difficulty::Hard);
                    missing = sr::resolveSamples(chart, assets.samples);
                    notes = sr::computeStats(chart).noteCount;
                }
            } catch (const std::exception& e) {
                std::cerr << "warn: " << dir.filename().string() << ": " << e.what() << '\n';
            }
        }
        if (hasChart) {
            ++playable;
        } else {
            ++eventOnly;
        }
        std::cout << dir.filename().string()
                  << "\tsong_pak=" << (hasSong ? 1 : 0)
                  << "\tchart=" << (hasChart ? 1 : 0)
                  << "\tnotes=" << notes
                  << "\tsamples=" << sampleCount
                  << "\tmissing=" << missing
                  << "\tcode=" << code
                  << "\ttitle=" << title << '\n';
    }
    std::cout << "playable=" << playable << "\tevent_only=" << eventOnly
              << "\ttotal=" << dirs.size() << '\n';
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            printUsage();
            return 1;
        }

        const std::string command = argv[1];
        if (command == "list") {
            if (argc != 3) {
                printUsage();
                return 1;
            }
            listArchive(argv[2]);
            return 0;
        }
        if (command == "cat") {
            if (argc < 4 || argc > 5) {
                printUsage();
                return 1;
            }
            const std::filesystem::path out = argc == 5 ? std::filesystem::path(argv[4]) : std::filesystem::path();
            catEntry(argv[2], argv[3], argc == 5 ? &out : nullptr);
            return 0;
        }
        if (command == "chart") {
            if (argc < 3) {
                printUsage();
                return 1;
            }
            Difficulty difficulty = Difficulty::Hard;
            bool autoMode = false;
            std::filesystem::path csv;
            bool hasCsv = false;
            for (int i = 3; i < argc; ++i) {
                const std::string arg = argv[i];
                if (arg == "--difficulty" && i + 1 < argc) {
                    if (!sr::parseDifficulty(argv[++i], difficulty)) {
                        throw std::runtime_error("bad difficulty: " + std::string(argv[i]));
                    }
                } else if (arg == "--auto") {
                    autoMode = true;
                } else if (arg == "--csv" && i + 1 < argc) {
                    csv = argv[++i];
                    hasCsv = true;
                } else {
                    throw std::runtime_error("unknown argument: " + arg);
                }
            }
            chartCommand(argv[2], difficulty, autoMode, hasCsv ? &csv : nullptr);
            return 0;
        }
        if (command == "manifest") {
            if (argc != 3) {
                printUsage();
                return 1;
            }
            manifestCommand(argv[2]);
            return 0;
        }

        printUsage();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
