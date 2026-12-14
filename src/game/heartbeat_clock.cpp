#include "game/heartbeat_clock.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace sr::game {

namespace {

constexpr std::int64_t kBlockUs = 100000;

std::int64_t secondsToUs(double seconds) {
    return static_cast<std::int64_t>(std::llround(seconds * 1000000.0));
}

} // namespace

struct HeartbeatClock::Impl {
    HeartbeatMode mode = HeartbeatMode::Legacy5;
    TimerSource source = TimerSource::Simulated;

    std::int64_t startUs = 0;
    std::int64_t nextTick = 0;
    double renderAccumulator = 0.0;

#ifdef _WIN32
    UINT timerId = 0;
    std::atomic<bool> osActive{false};
    std::atomic<std::uint64_t> osProduced{0};
    std::atomic<std::uint64_t> osConsumed{0};
    std::atomic<int> osSub{0};
    bool periodSet = false;

    static void CALLBACK timerProc(UINT, UINT, DWORD_PTR user, DWORD_PTR, DWORD_PTR) {
        auto* self = reinterpret_cast<Impl*>(user);
        const int sub = self->osSub.fetch_add(1, std::memory_order_relaxed) + 1;
        bool tick = false;
        if (self->mode == HeartbeatMode::Legacy5) {
            tick = sub == 6 || sub == 13 || sub == 20;
        } else {
            tick = sub == 3 || sub == 6 || sub == 10;
        }
        if (tick) {
            self->osSub.store(0, std::memory_order_relaxed);
            self->osProduced.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void stopOs() {
        if (timerId != 0) {
            timeKillEvent(timerId);
            timerId = 0;
        }
        osActive.store(false, std::memory_order_relaxed);
        if (periodSet) {
            timeEndPeriod(1);
            periodSet = false;
        }
    }

    void startOs() {
        stopOs();
        if (source != TimerSource::Os) {
            return;
        }
        if (mode != HeartbeatMode::Legacy5 && mode != HeartbeatMode::Legacy10) {
            return;
        }
        if (timeBeginPeriod(1) == TIMERR_NOERROR) {
            periodSet = true;
        }
        osSub.store(0, std::memory_order_relaxed);
        osProduced.store(0, std::memory_order_relaxed);
        osConsumed.store(0, std::memory_order_relaxed);
        const UINT period = mode == HeartbeatMode::Legacy5 ? 5 : 10;
        timerId = timeSetEvent(period, 1, &Impl::timerProc,
                               reinterpret_cast<DWORD_PTR>(this), TIME_PERIODIC);
        osActive.store(timerId != 0, std::memory_order_relaxed);
    }
#endif
};

HeartbeatClock::HeartbeatClock() : impl_(std::make_unique<Impl>()) {}

HeartbeatClock::~HeartbeatClock() {
#ifdef _WIN32
    if (impl_ != nullptr) {
        impl_->stopOs();
    }
#endif
}

void HeartbeatClock::setMode(HeartbeatMode mode) {
    if (impl_ == nullptr || impl_->mode == mode) {
        return;
    }
#ifdef _WIN32
    impl_->stopOs();
#endif
    impl_->mode = mode;
}

void HeartbeatClock::setTimerSource(TimerSource source) {
    if (impl_ == nullptr || impl_->source == source) {
        return;
    }
#ifdef _WIN32
    impl_->stopOs();
#endif
    impl_->source = source;
}

HeartbeatMode HeartbeatClock::mode() const {
    return impl_ != nullptr ? impl_->mode : HeartbeatMode::Legacy5;
}

TimerSource HeartbeatClock::timerSource() const {
    return impl_ != nullptr ? impl_->source : TimerSource::Simulated;
}

bool HeartbeatClock::usingOsTimer() const {
#ifdef _WIN32
    return impl_ != nullptr && impl_->osActive.load(std::memory_order_relaxed);
#else
    return false;
#endif
}

bool HeartbeatClock::osTimerSupported() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

void HeartbeatClock::legacyOffsetsUs(HeartbeatMode mode, std::int64_t& first,
                                     std::int64_t& second, std::int64_t& third) {
    first = 30000;
    second = mode == HeartbeatMode::Legacy10 ? 60000 : 65000;
    third = 100000;
}

void HeartbeatClock::reset(double monotonicSeconds) {
    if (impl_ == nullptr) {
        return;
    }
    impl_->startUs = secondsToUs(monotonicSeconds);
    impl_->nextTick = 0;
    impl_->renderAccumulator = 0.0;

#ifdef _WIN32
    if (impl_->source == TimerSource::Os &&
        (impl_->mode == HeartbeatMode::Legacy5 ||
         impl_->mode == HeartbeatMode::Legacy10)) {
        impl_->startOs();
    } else {
        impl_->stopOs();
    }
#endif
}

int HeartbeatClock::advance(double monotonicSeconds, double deltaSeconds) {
    if (impl_ == nullptr) {
        return 0;
    }

#ifdef _WIN32
    if (impl_->source == TimerSource::Os &&
        impl_->osActive.load(std::memory_order_relaxed)) {
        const auto produced = impl_->osProduced.load(std::memory_order_relaxed);
        const auto consumed = impl_->osConsumed.load(std::memory_order_relaxed);
        if (produced <= consumed) {
            return 0;
        }
        impl_->osConsumed.store(produced, std::memory_order_relaxed);
        return static_cast<int>(std::min<std::uint64_t>(produced - consumed, 1000));
    }
#endif

    if (impl_->mode == HeartbeatMode::Render30) {
        impl_->renderAccumulator += std::max(0.0, deltaSeconds);
        const double tickCount = impl_->renderAccumulator * 30.0;
        const int ticks = static_cast<int>(std::floor(tickCount + 1e-9));
        impl_->renderAccumulator -= static_cast<double>(ticks) / 30.0;
        if (impl_->renderAccumulator < 0.0) {
            impl_->renderAccumulator = 0.0;
        }
        return ticks;
    }

    const auto nowUs = secondsToUs(monotonicSeconds);
    if (nowUs <= impl_->startUs) {
        return 0;
    }

    int ticks = 0;
    while (ticks < 1000) {
        std::int64_t tickUs = 0;
        if (impl_->mode == HeartbeatMode::Smooth30) {
            tickUs = impl_->startUs + (impl_->nextTick + 1) * 1000000 / 30;
        } else {
            std::int64_t first = 0;
            std::int64_t second = 0;
            std::int64_t third = 0;
            legacyOffsetsUs(impl_->mode, first, second, third);
            const auto block = impl_->nextTick / 3;
            const auto slot = impl_->nextTick % 3;
            const std::int64_t offset = slot == 0 ? first : (slot == 1 ? second : third);
            tickUs = impl_->startUs + block * kBlockUs + offset;
        }
        if (tickUs > nowUs) {
            break;
        }
        ++impl_->nextTick;
        ++ticks;
    }
    return ticks;
}

} // namespace sr::game
