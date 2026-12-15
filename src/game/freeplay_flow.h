#pragma once

#include "game/timeline_clock.h"

#include <cstdint>
#include <vector>

namespace sr::game {

// Runtime mirror of TMusicUnit+0x138 states 1..7.
// Track1/Track3 are kept as explicit states for future BGA/video cues.
enum class FreePlayPhase {
    Idle,
    Intro,
    Track1,
    Play,
    Track3,
    Fade,
    RetryWait,
    Done,
};

enum class FreePlayAction {
    Retry,
    Continue,
};

struct FreePlayConfig {
    ClockMode clock = ClockMode::Original;
    int autoFree = 0; // 0 = off, 1 = Auto, 2 = Demo
    bool anime = true;
    int wordMode = 1; // 0 = off, 1 = normal, 2 = high quality
    int clearGauge = 40;
};

struct FreePlayTickInput {
    int deltaTicks = 1;
    std::int64_t judgeWords = 0;
    int gauge = 20;
    bool streamEnded = false;
    bool escHeld = false;
    bool anyKeyPressed = false;
};

struct FreePlayStatus {
    FreePlayPhase phase = FreePlayPhase::Idle;
    int introTicks = 0;
    int fadeTicks = 0;
    int countdownTicks = 0;
    int overlayFrame = -1;
    bool overlayVisible = false;
    int resultCode = -1;
    bool clear = false;
    bool failed = false;
    bool aborted = false;
    // Retail +0x2D64: set on abort; consumed by the result/score side.
    bool skip = false;
};

const char* phaseName(FreePlayPhase phase);

// Pure timeline/state machine. It does not own audio, input devices or the
// judge; the host feeds the current gauge/stream state and consumes the
// one-shot requests.
class FreePlayFlow {
public:
    struct Constants {
        static constexpr int kIntroClosedTicks = 60;
        static constexpr int kIntroOpenTicks = 21;
        static constexpr int kIntroTicks = kIntroClosedTicks + kIntroOpenTicks;
        static constexpr int kFadeTicks = 21;
        static constexpr int kRetryFirstFrameTicks = 60;
        static constexpr int kRetryFrameTicks = 30;
        static constexpr int kRetryGameOverTick = 360;
        static constexpr int kRetryTimeoutTicks = 420;
        static constexpr int kEscHoldTicks = 30;
        static constexpr int kOverlayGameOverFrame = 11;
    };

    void start(const FreePlayConfig& config);
    // Used by --time / seek / A-B loops: skip Intro/Track1 and enter Play.
    void startAtPlay(const FreePlayConfig& config);
    const FreePlayConfig& config() const { return config_; }

    void queueAction(FreePlayAction action);
    void tick(const FreePlayTickInput& input);

    const FreePlayStatus& status() const { return status_; }
    FreePlayPhase phase() const { return status_.phase; }

    bool takePlaybackStart();
    bool takeRetryRequested();
    bool takeContinueRequested();
    bool takeAbortRequested();

private:
    void step(const FreePlayTickInput& input);
    void enterRetryWait();
    void enterFade(bool clear, bool failed, bool aborted);
    void finish();
    void applyAction(FreePlayAction action);
    void updateOverlayFrame();

    FreePlayConfig config_;
    FreePlayStatus status_;
    std::vector<FreePlayAction> actions_;
    int escHoldTicks_ = 0;

    bool playbackStart_ = false;
    bool retryRequested_ = false;
    bool continueRequested_ = false;
    bool abortRequested_ = false;
};

} // namespace sr::game
