#define SDL_MAIN_HANDLED

#include "app/app_session.h"
#include "app/player_api.h"

#include <cstring>
#include <exception>
#include <memory>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

bool startsWithDash(const char* text) {
    return text != nullptr && text[0] == '-';
}

// Trainer-only options are routed to the direct trainer session; menu options
// (and a value-taking --play <songId>) stay in the Title/Song Select shell.
bool isDirectReaderInvocation(const std::vector<std::string>& args) {
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--songs" || arg == "--select" || arg == "--start-song" ||
            arg == "--list") {
            return false;
        }
        if (arg == "--play") {
            if (i + 1 >= args.size() || startsWithDash(args[i + 1].c_str())) {
                return true;
            }
            return false;
        }
    }
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--song" || arg == "--background" || arg == "--font" ||
            arg == "--screenshot" || arg == "--time" || arg == "--clef" ||
            arg == "--score" || arg == "--gauge" || arg == "--difficulty" ||
            arg == "--input-offset-ms" || arg == "--lyric-size" ||
            arg == "--lyric-y" || arg == "--mouth-unit-ms" ||
            arg == "--mouth-start-offset-ms" || arg == "--bganim-frame-ms" ||
            arg == "--bganim-fade-ms" || arg == "--speed" || arg == "--play" ||
            arg == "--no-audio" || arg == "--calibrate" || arg == "--hand-hints" ||
            arg == "--fixed60" || arg == "--loop-a" || arg == "--loop-b" ||
            arg == "--max-loops" || arg == "--music-timing" ||
            arg == "--no-layout" || arg == "--quit-on-end" ||
            arg == "--timing" || arg == "--clock" || arg == "--judge" ||
            arg == "--heartbeat" || arg == "--timer" || arg == "--fps-mode" ||
            arg == "--visual" || arg == "--reorder-ms" ||
            arg == "--output-latency-ms" || arg == "--flow-trace" ||
            arg == "--judge-trace" || arg == "--fixture" ||
            arg == "--fixture-inputs" || arg == "--fixture-trace" ||
            arg == "--capture-script" || arg == "--capture-video" ||
            arg == "--render-trace" || arg == "--draw-trace" ||
            arg == "--pixel-dump" || arg == "--pixel-indices" ||
            arg == "--pixel-every" || arg == "--fixture-fps" ||
            arg == "--auto-free" || arg == "--audio-clock" || arg == "--anime" ||
            arg == "--word" || arg == "--intro" || arg == "--no-intro") {
            return true;
        }
    }
    return false;
}

int runReaderArgs(const std::vector<std::string>& args,
                  std::unique_ptr<sr::app::AppSession>* session) {
    std::vector<std::string> storage;
    storage.reserve(args.size() + 1);
    storage.push_back("srplayer");
    storage.insert(storage.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(storage.size() + 1);
    for (auto& value : storage) {
        argv.push_back(value.data());
    }
    argv.push_back(nullptr);
    return sr::app::runReaderApp(static_cast<int>(storage.size()), argv.data(), session);
}

bool isPlayWithValue(const std::string& arg, std::size_t index,
                     const std::vector<std::string>& args) {
    return arg == "--play" && index + 1 < args.size() &&
           !startsWithDash(args[index + 1].c_str());
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::vector<std::string> rawArgs;
        rawArgs.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            rawArgs.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }

        // Extract repeatable --trainer-arg <arg> pairs before classifying the
        // invocation; --reader-arg remains as a legacy alias. Extra trainer
        // options are forwarded only to the in-process trainer session (useful
        // for headless/regression menu tests). --app-trace <file> is an
        // app-level debug hook consumed here so both menu and Trainer share
        // the same trace.
        std::vector<std::string> filtered;
        filtered.push_back(rawArgs[0]);
        std::vector<std::string> extraReaderArgs;
        for (std::size_t i = 1; i < rawArgs.size(); ++i) {
            if (rawArgs[i] == "--trainer-arg" || rawArgs[i] == "--reader-arg") {
                if (i + 1 >= rawArgs.size()) {
                    throw std::invalid_argument("missing value for " + rawArgs[i]);
                }
                extraReaderArgs.push_back(rawArgs[++i]);
                continue;
            }
            if (rawArgs[i] == "--app-trace") {
                if (i + 1 >= rawArgs.size()) {
                    throw std::invalid_argument("missing value for --app-trace");
                }
                sr::app::setAppTracePath(rawArgs[++i]);
                continue;
            }
            filtered.push_back(rawArgs[i]);
        }
        std::unique_ptr<sr::app::AppSession> appSession;

        if (isDirectReaderInvocation(filtered)) {
            std::vector<std::string> readerArgs(filtered.begin() + 1, filtered.end());
            readerArgs.insert(readerArgs.end(), extraReaderArgs.begin(),
                              extraReaderArgs.end());
            return runReaderArgs(readerArgs, &appSession);
        }

        bool oneShotLaunch = false;
        for (std::size_t i = 1; i < filtered.size(); ++i) {
            if (isPlayWithValue(filtered[i], i, filtered)) {
                oneShotLaunch = true;
            }
        }

        sr::app::SelectResumeState resume;
        for (;;) {
            std::vector<char*> menuArgv;
            menuArgv.reserve(filtered.size() + 1);
            for (auto& value : filtered) {
                menuArgv.push_back(value.data());
            }
            menuArgv.push_back(nullptr);

            sr::app::SelectLaunchRequest launch;
            const int menuRc = sr::app::runSelectApp(
                static_cast<int>(filtered.size()), menuArgv.data(), &launch, &resume,
                &appSession);
            if (launch.readerArgs.empty()) {
                return menuRc;
            }
            std::vector<std::string> readerArgs = launch.readerArgs;
            readerArgs.insert(readerArgs.end(), extraReaderArgs.begin(),
                              extraReaderArgs.end());
            const int readerRc = runReaderArgs(readerArgs, &appSession);
            if (oneShotLaunch) {
                return readerRc;
            }
            resume.startSong = launch.songId;
            resume.difficulty = launch.difficulty;
            resume.status = "trainer exited: " + std::to_string(readerRc);
            // --auto-launch is a first-session test hook; the returned menu
            // session must stay interactive (or honor --menu-auto-quit).
            std::vector<std::string> next;
            for (const auto& value : filtered) {
                if (value != "--auto-launch") {
                    next.push_back(value);
                }
            }
            filtered = std::move(next);
        }
    } catch (const std::exception& e) {
        std::cerr << "srplayer: " << e.what() << "\n";
        return 1;
    }
}
