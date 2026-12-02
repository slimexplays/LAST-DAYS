#include "ld/core/time.hpp"

#include <algorithm>
#include <cstdio>

namespace ld::core {
namespace {

constexpr std::uint64_t kPostApocDay0 = 1u;

}  // namespace

RunClock::RunClock(ClockConfig config) noexcept : config_(config) {}

std::uint64_t RunClock::dayLengthMs() const noexcept {
    return phase_ == Phase::Preparation ? config_.prepDayMs : config_.postDayMs;
}

std::uint64_t RunClock::remainingInDayMs() const noexcept {
    const std::uint64_t len = dayLengthMs();
    return msIntoDay_ >= len ? 0u : len - msIntoDay_;
}

std::uint64_t RunClock::prepRemainingMs() const noexcept {
    if (phase_ != Phase::Preparation) {
        return 0u;
    }
    const std::uint64_t total = config_.prepTotalMs();
    std::uint64_t elapsed = 0u;
    if (day_ > 0u) {
        elapsed = static_cast<std::uint64_t>(day_ - 1u) * config_.prepDayMs;
    }
    elapsed += msIntoDay_;
    return elapsed >= total ? 0u : total - elapsed;
}

void RunClock::advanceActive(std::uint64_t dtMs) noexcept {
    if (dtMs == 0u) {
        return;
    }

    totalActiveMs_ += dtMs;
    msIntoDay_ += dtMs;

    // Roll days. A frame can theoretically span more than one day boundary if
    // the app was stalled, so loop rather than assuming a single rollover.
    for (;;) {
        const std::uint64_t len = dayLengthMs();
        if (msIntoDay_ < len) {
            break;
        }
        msIntoDay_ -= len;

        if (phase_ == Phase::Preparation) {
            if (day_ >= config_.prepDays) {
                // Final preparation day finished: trigger the apocalypse.
                // Keep msIntoDay_ as-is: any leftover time already accumulated
                // in this call carries into apocalypse day 1. Zeroing it here
                // silently ate real elapsed time (caught by ld_tests).
                phase_ = Phase::Apocalypse;
                apocalypseTriggered_ = true;
                day_ = kPostApocDay0;
            } else {
                ++day_;
            }
        } else {
            ++day_;
        }
    }
}

bool RunClock::restore(const ClockSnapshot& snapshot) noexcept {
    if (!config_.valid()) {
        return false;
    }
    if (snapshot.day == 0u) {
        return false;
    }
    if (snapshot.phase == Phase::Preparation) {
        if (snapshot.day > config_.prepDays) {
            return false;
        }
        if (snapshot.msIntoDay >= config_.prepDayMs) {
            return false;
        }
    } else {
        if (snapshot.msIntoDay >= config_.postDayMs) {
            return false;
        }
    }

    phase_ = snapshot.phase;
    day_ = snapshot.day;
    msIntoDay_ = snapshot.msIntoDay;
    totalActiveMs_ = snapshot.totalActiveMs;
    apocalypseTriggered_ = (snapshot.phase == Phase::Apocalypse);
    return true;
}

ClockSnapshot RunClock::snapshot() const noexcept {
    ClockSnapshot out;
    out.phase = phase_;
    out.day = day_;
    out.msIntoDay = msIntoDay_;
    out.totalActiveMs = totalActiveMs_;
    return out;
}

bool RunClock::isNight() const noexcept {
    if (phase_ != Phase::Apocalypse) {
        return false;
    }
    // Night is the trailing window of the post-apocalyptic day.
    const std::uint64_t nightStart = config_.postDayMs - config_.postNightMs;
    return msIntoDay_ >= nightStart;
}

float RunClock::dayProgress01() const noexcept {
    const std::uint64_t len = dayLengthMs();
    if (len == 0u) {
        return 0.0f;
    }
    return static_cast<float>(static_cast<double>(msIntoDay_) / static_cast<double>(len));
}

const char* phaseName(Phase phase) noexcept {
    switch (phase) {
        case Phase::Preparation: return "preparation";
        case Phase::Apocalypse:  return "apocalypse";
    }
    return "unknown";
}

std::string formatClock(std::uint64_t ms) {
    const std::uint64_t totalSeconds = ms / 1000u;
    const std::uint64_t mm = totalSeconds / 60u;
    const std::uint64_t ss = totalSeconds % 60u;
    char buf[32];  // minutes are unbounded once %100 is gone
    std::snprintf(buf, sizeof(buf), "%02llu:%02llu",
                  static_cast<unsigned long long>(mm),
                  static_cast<unsigned long long>(ss));
    return std::string(buf);
}

}  // namespace ld::core
