#include "format/song_package.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void usage() {
    std::cout
        << "srvalidate - validate a standardized song package\n\n"
        << "usage:\n"
        << "  srvalidate <SONG_DIR> [--language en]\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
            usage();
            return argc < 2 ? 1 : 0;
        }

        const std::filesystem::path dir = argv[1];
        std::string language = "en";
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--language" && i + 1 < argc) {
                language = argv[++i];
            } else {
                throw std::runtime_error("unknown argument: " + arg);
            }
        }

        const auto report = sr::format::validateSongDirectory(dir, language);
        for (const auto& issue : report.issues) {
            std::cout << (issue.error ? "error: " : "warning: ") << issue.message << '\n';
        }
        std::cout << "errors=" << report.errorCount()
                  << " warnings=" << report.warningCount() << '\n';
        return report.ok() ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
