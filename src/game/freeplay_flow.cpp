#include "game/freeplay_flow.h"

#include <algorithm>

namespace sr::game {

const char* phaseName(FreePlayPhase phase) {
    switch (phase) {
    case FreePlayPhase::Idle: return "Idle";
    case FreePlayPhase::Intro: return "Intro";
    case FreePlayPhase::Track1: return "Track1";
    case FreePlayPhase::Play: return "Play";
    case FreePlayPhase::Track3: return "Track3";
    case FreePlayPhase::Fade: return "Fade";
    case FreePlayPhase::RetryWait: return "RetryWait";
    case FreePlayPhase::Done: return "Done";
    }
    return "?";
}

void FreePlayFlow::start(const FreePlayConfig& config) {
    config_ = config;
    status_ = FreePlayStatus{};
    status_.phase = FreePlayPhase::Intro;
    actions_.clear();
    escHoldTicks_ = 0;
    playbackStart_ = false;
    retryRequested_ = false;
    continueRequested_ = false;
    abortRequested_ = false;
}

void FreePlayFlow::startAtPlay(const FreePlayConfig& config) {
    config_ = config;
    status_ = FreePlayStatus{};
    status_.phase = FreePlayPhase::Play;
    actions_.clear();
    escHoldTicks_ = 0;
    playbackStart_ = false;
    retryRequested_ = false;
    continueRequested_ = false;
    abortRequested_ = false;
}

void FreePlayFlow::queueAction(FreePlayAction action) {
    if (actions_.size() < 32) {
        actions_.push_back(action);
    }
}

bool FreePlayFlow::takePlaybackStart() {
    const bool value = playbackStart_;
    playbackStart_ = false;
    return value;
}

bool FreePlayFlow::takeRetryRequested() {
    const bool value = retryRequested_;
    retryRequested_ = false;
    return value;
}

bool FreePlayFlow::takeContinueRequested() {
    const bool value = continueRequested_;
    continueRequested_ = false;
    return value;
}

bool FreePlayFlow::takeAbortRequested() {
    const bool value = abortRequested_;
    abortRequested_ = false;
    return value;
}

void FreePlayFlow::applyAction(FreePlayAction action) {
    if (status_.phase != FreePlayPhase::RetryWait) {
        return;
    }
    if (status_.overlayFrame >= Constants::kOverlayGameOverFrame) {
        return;
    }

    if (action == FreePlayAction::Retry) {
        status_.phase = FreePlayPhase::Play;
        status_.countdownTicks = 0;
        status_.fadeTicks = 0;
        status_.overlayFrame = -1;
        status_.overlayVisible = false;
        status_.clear = false;
        status_.failed = false;
        status_.aborted = false;
        escHoldTicks_ = 0;
        retryRequested_ = true;
    } else {
        enterFade(false, true, false);
        continueRequested_ = true;
    }
}

void FreePlayFlow::enterRetryWait() {
    status_.phase = FreePlayPhase::RetryWait;
    status_.countdownTicks = 0;
    status_.fadeTicks = 0;
    status_.overlayFrame = 0;
    status_.overlayVisible = true;
    status_.clear = false;
    status_.failed = true;
    status_.aborted = false;
}

void FreePlayFlow::enterFade(bool clear, bool failed, bool aborted) {
    status_.phase = FreePlayPhase::Fade;
    status_.fadeTicks = 0;
    status_.overlayFrame = -1;
    status_.overlayVisible = false;
    status_.clear = clear;
    status_.failed = failed;
    status_.aborted = aborted;
}

void FreePlayFlow::finish() {
    status_.phase = FreePlayPhase::Done;
    status_.resultCode = status_.aborted ? 2 : status_.clear ? 0 : 1;
    status_.overlayFrame = -1;
    status_.overlayVisible = false;
}

void FreePlayFlow::updateOverlayFrame() {
    if (status_.countdownTicks >= Constants::kRetryTimeoutTicks) {
        status_.overlayFrame = -1;
        status_.overlayVisible = false;
        return;
    }
    status_.overlayVisible = true;
    if (status_.countdownTicks < Constants::kRetryFirstFrameTicks) {
        status_.overlayFrame = 0;
    } else if (status_.countdownTicks < Constants::kRetryGameOverTick) {
        status_.overlayFrame =
            1 + (status_.countdownTicks - Constants::kRetryFirstFrameTicks) /
                    Constants::kRetryFrameTicks;
    } else {
        status_.overlayFrame = Constants::kOverlayGameOverFrame;
    }
}

void FreePlayFlow::tick(const FreePlayTickInput& input) {
    if (status_.phase == FreePlayPhase::Idle || status_.phase == FreePlayPhase::Done) {
        return;
    }

    const int delta = std::clamp(input.deltaTicks, 0, 1000);

    // Retry/continue are queued as events; consume them before advancing time.
    if (!actions_.empty()) {
        if (status_.phase == FreePlayPhase::RetryWait) {
            for (const auto action : actions_) {
                applyAction(action);
            }
        }
        actions_.clear();
    }

    // Esc hold and Demo any-key are checked once per host tick, matching the
    // top of 0x44E730. During Intro/Track1 the original skips and aborts
    // immediately; during Play it fades to the result screen.
    const bool abortable =
        status_.phase == FreePlayPhase::Intro ||
        status_.phase == FreePlayPhase::Track1 ||
        status_.phase == FreePlayPhase::Play;
    if (abortable) {
        bool abort = false;
        if (config_.autoFree == 2 && input.anyKeyPressed) {
            abort = true;
        }
        if (input.escHeld) {
            escHoldTicks_ += delta;
            // Retail checks `+2D68 > 0x1E` (strictly greater than 30): the
            // hold aborts on the 31st accumulated tick, not the 30th.
            if (escHoldTicks_ > Constants::kEscHoldTicks) {
                abort = true;
            }
        } else {
            escHoldTicks_ = 0;
        }

        if (abort) {
            status_.skip = true;
            if (status_.phase == FreePlayPhase::Play) {
                enterFade(false, false, true);
            } else {
                status_.aborted = true;
                status_.clear = false;
                status_.failed = false;
                finish();
            }
            abortRequested_ = true;
        }
    }

    // The retail stream-end check and Track3 completion are not gated by the
    // logic delta; a zero-delta update can transition Play -> Track3 and a
    // following zero-delta update can evaluate Track3 -> Fade/RetryWait.
    // The step loop below only runs on delta ticks, so handle those edges
    // here without advancing Track3 in the same update that entered it.
    if (delta == 0 && status_.phase == FreePlayPhase::Play && input.streamEnded) {
        status_.phase = FreePlayPhase::Track3;
    } else if (delta == 0 && status_.phase == FreePlayPhase::Track3) {
        if (input.gauge >= config_.clearGauge) {
            enterFade(true, false, false);
        } else {
            enterRetryWait();
        }
    }

    for (int i = 0; i < delta; ++i) {
        step(input);
    }
}

void FreePlayFlow::step(const FreePlayTickInput& input) {
    switch (status_.phase) {
    case FreePlayPhase::Intro:
        if (status_.introTicks < Constants::kIntroTicks) {
            ++status_.introTicks;
        }
        if (status_.introTicks >= Constants::kIntroTicks) {
            status_.phase = FreePlayPhase::Track1;
        }
        break;

    case FreePlayPhase::Track1:
        // v1: no BGA/video cue. Start audio on the following tick.
        status_.phase = FreePlayPhase::Play;
        escHoldTicks_ = 0;
        playbackStart_ = true;
        break;

    case FreePlayPhase::Play:
        if (input.streamEnded) {
            status_.phase = FreePlayPhase::Track3;
        }
        break;

    case FreePlayPhase::Track3:
        if (input.gauge >= config_.clearGauge) {
            enterFade(true, false, false);
        } else {
            enterRetryWait();
        }
        break;

    case FreePlayPhase::Fade:
        ++status_.fadeTicks;
        // Retail state 5 exits on `+140 > 0x15` (strictly greater than 21),
        // i.e. after the 22nd fade tick.
        if (status_.fadeTicks > Constants::kFadeTicks) {
            finish();
        }
        break;

    case FreePlayPhase::RetryWait:
        ++status_.countdownTicks;
        updateOverlayFrame();
        if (status_.countdownTicks >= Constants::kRetryTimeoutTicks) {
            enterFade(false, true, false);
        }
        break;

    case FreePlayPhase::Idle:
    case FreePlayPhase::Done:
        break;
    }
}

} // namespace sr::game
