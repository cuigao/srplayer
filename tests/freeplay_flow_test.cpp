#include "game/freeplay_flow.h"
#include "game/timeline_clock.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

sr::game::FreePlayTickInput makeInput(int gauge = 20) {
    sr::game::FreePlayTickInput input;
    input.deltaTicks = 1;
    input.gauge = gauge;
    return input;
}

void advanceToPlay(sr::game::FreePlayFlow& flow, sr::game::FreePlayConfig config) {
    flow.start(config);
    auto input = makeInput();
    for (int i = 0; i < sr::game::FreePlayFlow::Constants::kIntroTicks; ++i) {
        flow.tick(input);
    }
    expect(flow.phase() == sr::game::FreePlayPhase::Track1,
           "intro ends at Track1 after 81 ticks");
    flow.tick(input);
    expect(flow.phase() == sr::game::FreePlayPhase::Play,
           "Track1 advances to Play on the next tick");
    expect(flow.takePlaybackStart(), "playback start is requested once");
}

void enterRetryWait(sr::game::FreePlayFlow& flow, int gauge = 39) {
    auto input = makeInput(gauge);
    input.streamEnded = true;
    flow.tick(input); // Play -> Track3
    expect(flow.phase() == sr::game::FreePlayPhase::Track3,
           "stream end enters Track3");
    flow.tick(input); // Track3 -> RetryWait
    expect(flow.phase() == sr::game::FreePlayPhase::RetryWait,
           "gauge below 40 enters RetryWait");
    expect(flow.status().overlayVisible && flow.status().overlayFrame == 0,
           "RetryWait starts at overlay frame 0");
}

int simulateScans(int hz) {
    sr::game::TimelineClock clock;
    clock.setMode(sr::game::ClockMode::Original);
    clock.reset();
    double tickAccumulator = 0.0;
    int scans = 0;
    for (int i = 1; i <= hz; ++i) {
        const double audioMs = 1000.0 * static_cast<double>(i) / hz;
        const auto rawWords =
            static_cast<std::int64_t>(std::floor(audioMs * 88.2));
        tickAccumulator += 30.0 / static_cast<double>(hz);
        const int deltaTicks = static_cast<int>(tickAccumulator);
        tickAccumulator -= deltaTicks;
        if (clock.needsUpdate(rawWords, deltaTicks)) {
            ++scans;
            clock.advance(rawWords, deltaTicks);
        }
    }
    return scans;
}

std::vector<int> countdownFrameTicks(int hz) {
    sr::game::FreePlayConfig config;
    sr::game::FreePlayFlow flow;
    flow.startAtPlay(config);
    enterRetryWait(flow);

    std::vector<int> ticks;
    int lastFrame = flow.status().overlayFrame;
    double tickAccumulator = 0.0;
    for (int i = 0; i < hz * 16; ++i) {
        tickAccumulator += 30.0 / static_cast<double>(hz);
        const int deltaTicks = static_cast<int>(tickAccumulator);
        tickAccumulator -= deltaTicks;

        auto input = makeInput(39);
        input.deltaTicks = deltaTicks;
        flow.tick(input);

        if (flow.phase() != sr::game::FreePlayPhase::RetryWait) {
            break;
        }
        const int frame = flow.status().overlayFrame;
        if (frame != lastFrame) {
            ticks.push_back(flow.status().countdownTicks);
            lastFrame = frame;
        }
    }
    return ticks;
}

} // namespace

int main() {
    {
        sr::game::FreePlayConfig config;
        sr::game::FreePlayFlow flow;
        flow.startAtPlay(config);
        auto input = makeInput(39);
        input.streamEnded = true;
        input.deltaTicks = 0;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Track3,
               "zero-delta stream end enters Track3");
    }

    // --- TimelineClock -----------------------------------------------------
    {
        sr::game::TimelineClock clock;
        clock.setMode(sr::game::ClockMode::Original);
        clock.reset();
        expect(!clock.needsUpdate(0, 0),
               "same position and delta does not update");
        expect(clock.needsUpdate(882, 0),
               "882 words starts a new bucket and update");
        auto window = clock.window();
        expect(window.loWords == 0 && window.nowWords == 0,
               "initial window is [0,0]");
        clock.advance(882, 0);
        window = clock.window();
        expect(window.loWords == 0 && window.nowWords == 884,
               "now advances, lo stays without a delta tick");
        expect(!clock.needsUpdate(1763, 0),
               "1763 words is still the 882 bucket");
        clock.advance(1763, 0);
        window = clock.window();
        expect(window.loWords == 0 && window.nowWords == 884,
               "sub-quantum words keep the window");
        expect(clock.needsUpdate(1764, 1),
               "delta tick forces an update");
        clock.advance(1764, 1);
        window = clock.window();
        expect(window.loWords == 1766 && window.nowWords == 1766,
               "delta tick collapses lo to now");
        expect(!clock.needsUpdate(1764, 0),
               "no update after lo collapsed");

        clock.setMode(sr::game::ClockMode::Precise);
        clock.reset(1234);
        window = clock.window();
        expect(window.loWords == 1234 && window.nowWords == 1234,
               "precise mode keeps raw words");
        clock.advance(1300, 0);
        window = clock.window();
        expect(window.loWords == 1300 && window.nowWords == 1300,
               "precise advances lo and now together");

        clock.setMode(sr::game::ClockMode::Original);
        clock.reset(881120);
        expect(clock.needsUpdate(882002, 0),
               "trace 2244: position change triggers update");
        clock.advance(882002, 0);
        window = clock.window();
        expect(window.loWords == 881120 && window.nowWords == 882002,
               "trace 2244 window [881120,882002]");
        expect(clock.needsUpdate(883766, 1),
               "trace 2244: delta tick triggers update");
        clock.advance(883766, 1);
        window = clock.window();
        expect(window.loWords == 883766 && window.nowWords == 883766,
               "trace 2245: delta collapses lo");
        expect(clock.needsUpdate(885530, 0),
               "trace 2245: position change triggers update");
        clock.advance(885530, 0);
        window = clock.window();
        expect(window.loWords == 883766 && window.nowWords == 885530,
               "trace 2246 window [883766,885530]");
        expect(clock.needsUpdate(886412, 1),
               "trace 2246: delta tick triggers update");
        clock.advance(886412, 1);
        window = clock.window();
        expect(window.loWords == 886412 && window.nowWords == 886412,
               "trace 2247: delta collapses lo again");

        const auto mapped = sr::game::TimelineClock::wordsAt(
            10000, 10.0, 10.005, 88200, 200000);
        expect(mapped == 10441, "5 ms maps to 441 words without 10 ms rounding");
        const auto earlier = sr::game::TimelineClock::wordsAt(
            10000, 10.0, 9.995, 88200, 200000);
        expect(earlier == 9559, "pre-anchor event maps before the anchor");

        expect(sr::game::TimelineClock::timerWordsFromMs(0) == 0,
               "TIMER MusicTimingMode at 0 ms is 0 words");
        expect(sr::game::TimelineClock::timerWordsFromMs(1) == 88,
               "TIMER mode: 1 ms -> 88 words (ms*88 + ms/5)");
        expect(sr::game::TimelineClock::timerWordsFromMs(5) == 441,
               "TIMER mode: 5 ms -> 441 words");
        expect(sr::game::TimelineClock::timerWordsFromMs(10) == 882,
               "TIMER mode: 10 ms -> 882 words");
        expect(sr::game::TimelineClock::timerWordsFromMs(250) == 22050,
               "TIMER mode: 250 ms -> 22050 words");
        expect(sr::game::TimelineClock::timerWordsFromMs(1000) == 88200,
               "TIMER mode: 1000 ms -> 88200 words");
    }

    sr::game::FreePlayConfig config;

    // --- Intro -------------------------------------------------------------
    {
        sr::game::FreePlayFlow flow;
        flow.start(config);
        expect(flow.phase() == sr::game::FreePlayPhase::Intro, "starts in Intro");
        auto input = makeInput();
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kIntroClosedTicks; ++i) {
            flow.tick(input);
        }
        expect(flow.status().introTicks == 60, "60 closed ticks");
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kIntroOpenTicks - 1; ++i) {
            flow.tick(input);
        }
        expect(flow.phase() == sr::game::FreePlayPhase::Intro,
               "still Intro before the last opening tick");
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Track1,
               "81 ticks end the intro");
    }

    // --- Clear -------------------------------------------------------------
    {
        sr::game::FreePlayFlow flow;
        advanceToPlay(flow, config);
        auto input = makeInput(40);
        input.streamEnded = true;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Track3, "clear enters Track3");
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Fade, "gauge 40 enters Fade");
        expect(flow.status().clear, "clear flag set");
        expect(!flow.status().overlayVisible, "clear has no overlay");
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kFadeTicks; ++i) {
            flow.tick(input);
        }
        expect(flow.phase() == sr::game::FreePlayPhase::Fade,
               "fade does not end at 21 ticks");
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Done,
               "fade ends after 22 ticks");
        expect(flow.status().resultCode == 0, "clear result code 0");
    }

    // --- Fail + frame timeline + retry ------------------------------------
    {
        sr::game::FreePlayFlow flow;
        advanceToPlay(flow, config);
        enterRetryWait(flow);

        auto input = makeInput(39);
        for (int i = 0; i < 60; ++i) {
            flow.tick(input);
        }
        expect(flow.status().overlayFrame == 1, "frame 1 at 60 ticks");
        for (int i = 0; i < 30; ++i) {
            flow.tick(input);
        }
        expect(flow.status().overlayFrame == 2, "frame 2 at 90 ticks");
        for (int i = 0; i < 240; ++i) {
            flow.tick(input);
        }
        expect(flow.status().overlayFrame == 10, "frame 10 at 330 ticks");
        for (int i = 0; i < 30; ++i) {
            flow.tick(input);
        }
        expect(flow.status().overlayFrame == 11, "GAME OVER frame 11 at 360 ticks");

        // Retry is ignored during GAME OVER.
        flow.queueAction(sr::game::FreePlayAction::Retry);
        flow.tick(makeInput());
        expect(flow.phase() == sr::game::FreePlayPhase::RetryWait,
               "retry is ignored on frame 11");

        // A new flow reaches the retry prompt, then retries.
        sr::game::FreePlayFlow retryFlow;
        advanceToPlay(retryFlow, config);
        enterRetryWait(retryFlow);
        retryFlow.queueAction(sr::game::FreePlayAction::Retry);
        auto live = makeInput(39);
        retryFlow.tick(live);
        expect(retryFlow.phase() == sr::game::FreePlayPhase::Play,
               "retry returns to Play");
        expect(retryFlow.takeRetryRequested(), "retry request is one-shot");
        expect(!retryFlow.status().overlayVisible, "retry hides overlay");

        // Continue from frame 0 -> Fade -> result 1.
        sr::game::FreePlayFlow continueFlow;
        advanceToPlay(continueFlow, config);
        enterRetryWait(continueFlow);
        continueFlow.queueAction(sr::game::FreePlayAction::Continue);
        continueFlow.tick(makeInput(39));
        expect(continueFlow.phase() == sr::game::FreePlayPhase::Fade,
               "continue enters Fade");
        expect(continueFlow.takeContinueRequested(), "continue request is one-shot");
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kFadeTicks; ++i) {
            continueFlow.tick(makeInput(39));
        }
        expect(continueFlow.status().resultCode == 1, "continue result code 1");
    }

    // --- Timeout ----------------------------------------------------------
    {
        sr::game::FreePlayFlow flow;
        advanceToPlay(flow, config);
        enterRetryWait(flow);
        auto input = makeInput(39);
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kRetryTimeoutTicks; ++i) {
            flow.tick(input);
        }
        expect(flow.phase() == sr::game::FreePlayPhase::Fade,
               "420 ticks enter Fade");
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kFadeTicks + 1; ++i) {
            flow.tick(input);
        }
        expect(flow.status().resultCode == 1, "timeout result code 1");
    }

    // --- Esc hold / Demo abort -------------------------------------------
    {
        sr::game::FreePlayFlow flow;
        advanceToPlay(flow, config);
        auto input = makeInput();
        input.escHeld = true;
        for (int i = 0; i < 29; ++i) {
            flow.tick(input);
        }
        expect(flow.phase() == sr::game::FreePlayPhase::Play, "29 tick Esc hold does not abort");
        input.escHeld = false;
        flow.tick(input); // release resets the counter
        input.escHeld = true;
        for (int i = 0; i < 29; ++i) {
            flow.tick(input);
        }
        expect(flow.phase() == sr::game::FreePlayPhase::Play,
               "hold counter resets after release");
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Play,
               "30 tick Esc hold does not abort");
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Fade,
               "31 tick Esc hold aborts");
        expect(flow.takeAbortRequested(), "abort request is one-shot");
        for (int i = 0; i < sr::game::FreePlayFlow::Constants::kFadeTicks + 1; ++i) {
            flow.tick(makeInput());
        }
        expect(flow.status().resultCode == 2, "abort result code 2");
        expect(flow.status().skip, "abort sets skip flag");

        sr::game::FreePlayConfig demo = config;
        demo.autoFree = 2;
        sr::game::FreePlayFlow demoFlow;
        advanceToPlay(demoFlow, demo);
        auto demoInput = makeInput();
        demoInput.anyKeyPressed = true;
        demoFlow.tick(demoInput);
        expect(demoFlow.phase() == sr::game::FreePlayPhase::Fade,
               "Demo any-key aborts");
        expect(demoFlow.takeAbortRequested(), "Demo abort request");

        sr::game::FreePlayConfig autoFree = config;
        autoFree.autoFree = 1;
        sr::game::FreePlayFlow autoFlow;
        advanceToPlay(autoFlow, autoFree);
        autoFlow.tick(demoInput);
        expect(autoFlow.phase() == sr::game::FreePlayPhase::Play,
               "AutoFree does not abort on any key");
    }

    // --- Zero-delta stream end and Track3 completion ----------------------
    {
        sr::game::FreePlayFlow flow;
        flow.startAtPlay(config);
        auto input = makeInput();
        input.deltaTicks = 0;
        input.streamEnded = true;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Track3,
               "zero-delta stream end enters Track3");
        input.streamEnded = false;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::RetryWait,
               "next zero-delta update completes Track3");
    }

    // --- Large delta ------------------------------------------------------
    {
        sr::game::FreePlayFlow flow;
        flow.start(config);
        auto input = makeInput();
        input.deltaTicks = sr::game::FreePlayFlow::Constants::kIntroTicks;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Track1,
               "large delta advances the intro without skipping Track1");
        input.deltaTicks = 1;
        flow.tick(input);
        expect(flow.phase() == sr::game::FreePlayPhase::Play,
               "next tick enters Play");
    }

    // --- startAtPlay / intro abort ---------------------------------------
    {
        sr::game::FreePlayFlow flow;
        flow.startAtPlay(config);
        expect(flow.phase() == sr::game::FreePlayPhase::Play,
               "startAtPlay enters Play directly");

        sr::game::FreePlayFlow escIntro;
        escIntro.start(config);
        auto input = makeInput();
        input.escHeld = true;
        input.deltaTicks = sr::game::FreePlayFlow::Constants::kEscHoldTicks + 1;
        escIntro.tick(input);
        expect(escIntro.phase() == sr::game::FreePlayPhase::Done,
               "Esc hold during Intro aborts immediately");
        expect(escIntro.status().resultCode == 2,
               "intro abort result code 2");
        expect(escIntro.status().skip, "intro abort sets skip flag");
        expect(escIntro.takeAbortRequested(), "intro abort request");

        sr::game::FreePlayConfig demo = config;
        demo.autoFree = 2;
        sr::game::FreePlayFlow demoIntro;
        demoIntro.start(demo);
        auto demoInput = makeInput();
        demoInput.anyKeyPressed = true;
        demoIntro.tick(demoInput);
        expect(demoIntro.phase() == sr::game::FreePlayPhase::Done,
               "Demo any-key during Intro aborts immediately");
        expect(demoIntro.status().resultCode == 2,
               "intro Demo abort result code 2");
    }

    // --- frame-rate replay: Original scan cadence ------------------------
    {
        const int scans144 = simulateScans(144);
        const int scans60 = simulateScans(60);
        const int scans30 = simulateScans(30);
        expect(scans144 >= 100 && scans144 <= 120,
               "144 Hz Original scans near 100 Hz, not every frame");
        expect(scans60 >= 55 && scans60 <= 65,
               "60 Hz Original scans at ~60 Hz");
        expect(scans30 >= 28 && scans30 <= 32,
               "30 Hz Original scans at ~30 Hz");
    }

    // --- frame-rate replay: countdown frames use 30 Hz ticks -------------
    {
        const std::vector<int> expected = {
            60, 90, 120, 150, 180, 210, 240, 270, 300, 330, 360};
        const auto ticks144 = countdownFrameTicks(144);
        const auto ticks60 = countdownFrameTicks(60);
        const auto ticks30 = countdownFrameTicks(30);
        expect(ticks144 == expected, "144 Hz countdown frame ticks");
        expect(ticks60 == expected, "60 Hz countdown frame ticks");
        expect(ticks30 == expected, "30 Hz countdown frame ticks");
    }

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "freeplay flow ok\n";
    return 0;
}
