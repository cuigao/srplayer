#include "import/song_import.h"
#include "import/ui_import.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void usage() {
    std::cout
        << "srimport - import original song assets into the standardized package format\n\n"
        << "usage:\n"
        << "  srimport --game <GAME_DIR> --song <ID> --out <OUT_DIR> [--language en]\n"
        << "  srimport --song <SONG_DIR> --out <OUT_DIR> [--language en]\n"
        << "  srimport --ui --game <GAME_DIR> --out <UI_DIR>\n"
        << "  srimport --list-songs --game <GAME_DIR>\n\n"
        << "example:\n"
        << "  srimport --game <GAME_DIR> --song SR01 --out data/songs/SR01\n"
        << "  srimport --song <EXTRA_SONG_DIR> --out data/songs/EXTRA\n"
        << "  srimport --ui --game <GAME_DIR> --out assets/ui/original\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        sr::import::ImportOptions options;
        bool hasGame = false;
        bool hasSong = false;
        bool hasOut = false;
        bool uiMode = false;
        bool listSongs = false;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--game" && i + 1 < argc) {
                options.gameDir = argv[++i];
                hasGame = true;
            } else if (arg == "--song" && i + 1 < argc) {
                options.songId = argv[++i];
                hasSong = true;
            } else if (arg == "--out" && i + 1 < argc) {
                options.outDir = argv[++i];
                hasOut = true;
            } else if (arg == "--language" && i + 1 < argc) {
                options.language = argv[++i];
            } else if (arg == "--ui") {
                uiMode = true;
            } else if (arg == "--list-songs") {
                listSongs = true;
            } else if (arg == "--help" || arg == "-h") {
                usage();
                return 0;
            } else {
                throw std::runtime_error("unknown argument: " + arg);
            }
        }

        if (listSongs) {
            if (!hasGame) {
                usage();
                return 1;
            }
            const std::filesystem::path songRoot =
                std::filesystem::path(options.gameDir) / "Song";
            if (!std::filesystem::is_directory(songRoot)) {
                std::cerr << "error: Song directory not found under "
                          << options.gameDir.string() << "\n";
                return 1;
            }
            for (const auto& entry : std::filesystem::directory_iterator(songRoot)) {
                if (entry.is_directory() &&
                    std::filesystem::exists(entry.path() / "Song.pak")) {
                    std::cout << entry.path().filename().string() << "\n";
                }
            }
            return 0;
        }

        const bool directSongPath =
            hasSong && std::filesystem::exists(std::filesystem::path(options.songId) / "Song.pak");
        if (!hasOut || (!uiMode && !hasSong) ||
            (uiMode && !hasGame) ||
            (!uiMode && !hasGame && !directSongPath)) {
            usage();
            return 1;
        }

        if (uiMode) {
            sr::import::UiImportOptions uiOptions;
            uiOptions.gameDir = options.gameDir;
            uiOptions.outDir = options.outDir;
            uiOptions.language = options.language;
            const auto result = sr::import::importUi(uiOptions);
            std::cout << "ui_dir=" << result.uiDir.string() << '\n'
                      << "textures=" << result.textures << '\n';
            for (const auto& missing : result.missing) {
                std::cout << "missing=" << missing << '\n';
            }
            return 0;
        }

        const auto result = sr::import::importSong(options);
        std::cout << "song_dir=" << result.songDir.string() << '\n'
                  << "notes=" << result.notes << '\n'
                  << "lyrics=" << result.lyrics << '\n'
                  << "samples=" << result.samples << '\n'
                  << "images=" << result.images << '\n'
                  << "source=" << result.sourceFiles << '\n'
                  << "skipped=" << result.skipped << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
