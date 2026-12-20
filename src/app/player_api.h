#pragma once

#include <string>
#include <vector>

namespace sr::app {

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
                 const SelectResumeState* resume);

// Runs the chart reader / training / headless fixture session. Arguments are
// the direct-reader command line (--song, --fixture, --screenshot, ...).
int runReaderApp(int argc, char** argv);

} // namespace sr::app
