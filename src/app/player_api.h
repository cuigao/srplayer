#pragma once

#include <memory>
#include <string>
#include <vector>

namespace sr::app {

class AppSession;

// In-process request returned by the Title/Song Select front end when the
// player selects a song. The unified srplayer binary runs the reader session
// directly instead of spawning a child process.
struct SelectLaunchRequest {
    std::vector<std::string> readerArgs;
    std::string songId;
    int difficulty = 0;
};

// State carried across an in-process Reader -> Song Select return.
struct SelectResumeState {
    std::string startSong;
    int difficulty = -1; // -1 keeps the menu default
    std::string status;
};

// Runs the Title/Song Select front end. When launchOut is non-null, selecting
// a song returns with launchOut populated (no child process/spawn). argv[0]
// is used for locating relative resources next to the executable.
int runSelectApp(int argc, char** argv, SelectLaunchRequest* launchOut,
                 const SelectResumeState* resume,
                 std::unique_ptr<AppSession>* session = nullptr);

// Runs the chart reader / training / headless fixture session. Arguments are
// the direct-reader command line (--song, --fixture, --screenshot, ...).
// When session is non-null the Reader reuses (or populates) the shared window.
int runReaderApp(int argc, char** argv,
                 std::unique_ptr<AppSession>* session = nullptr);

} // namespace sr::app
