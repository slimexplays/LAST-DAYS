#pragma once

#include <cstdint>
#include <string>

namespace ld::core {

/// The two macro phases of a run.
enum class Phase : std::uint8_t {
    Preparation = 0,  ///< Five in-game days before the apocalypse.
    Apocalypse  = 1,  ///< Post-apocalypse survival.
};

/// Tunable durations for the run clock.
///
/// Preparation: 5 days x 20 min active = 100 min total (brief requirement).
/// Apocalypse: 1 day = 30 min active, of which the last 10 min are night.
struct ClockConfig {
    std::uint32_t prepDayMs   = 20u * 60u * 1000u;
    std::uint32_t prepDays    = 5u;
    std::uint32_t postDayMs   = 30u * 60u * 1000u;
    std::uint32_t postNightMs = 10u * 60u * 1000u;

    [[nodiscard]] constexpr std::uint64_t prepTotalMs() const noexcept {
        return static_cast<std::uint64_t>(prepDayMs) * static_cast<std::uint64_t>(prepDays);
    }

    [[nodiscard]] constexpr bool valid() const noexcept {
        return prepDayMs > 0u && prepDays > 0u && postDayMs > 0u && postNightMs > 0u &&
               postNightMs < postDayMs;
    }
};

/// Serialisable clock state. This is what a save file persists verbatim.
struct ClockSnapshot {
    Phase phase                  = Phase::Preparation;
    std::uint32_t day            = 1u;
    std::uint64_t msIntoDay      = 0u;
    std::uint64_t totalActiveMs  = 0u;

    friend bool operator==(const ClockSnapshot&, const ClockSnapshot&) = default;
};

/// Deterministic run clock.
///
/// Design contract, and the reason this type exists at all:
///
///   * The clock advances ONLY through explicit advanceActive() calls made by
///     the frame loop while the game is in the foreground.
///   * It never reads the wall clock, uptime, or any system time source.
///   * Therefore closing the app, suspending it, or killing the process cannot
///     advance or drift the in-game clock. Time is paused by construction, not
///     by remembering to pause it.
///   * On resume the saved snapshot restores the exact remaining time.
///
/// This is deliberately a pure value-type state machine so it can be unit
/// tested on a headless host with no Android, no GPU and no emulator.
class RunClock {
public:
    explicit RunClock(ClockConfig config = {}) noexcept;

    /// Advance the clock by `dtMs` of *active gameplay* time.
    ///
    /// Crossing a day boundary rolls the day; crossing the final preparation
    /// day transitions to Phase::Apocalypse exactly once. Left-over time
    /// carries into the new day. `dtMs` is expected to be one frame's worth
    /// (a few thousand ms at most); it is not a wall-clock delta.
    void advanceActive(std::uint64_t dtMs) noexcept;

    /// Restore a saved snapshot. Returns false and leaves the clock untouched
    /// if the snapshot is corrupt or out of range.
    [[nodiscard]] bool restore(const ClockSnapshot& snapshot) noexcept;

    [[nodiscard]] ClockSnapshot snapshot() const noexcept;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }
    [[nodiscard]] std::uint32_t day() const noexcept { return day_; }
    [[nodiscard]] std::uint64_t msIntoDay() const noexcept { return msIntoDay_; }
    [[nodiscard]] std::uint64_t totalActiveMs() const noexcept { return totalActiveMs_; }
    [[nodiscard]] std::uint64_t dayLengthMs() const noexcept;
    [[nodiscard]] std::uint64_t remainingInDayMs() const noexcept;

    /// Milliseconds left in the preparation phase, or 0 once it is over.
    [[nodiscard]] std::uint64_t prepRemainingMs() const noexcept;

    /// True only in the apocalypse phase, during the night window.
    [[nodiscard]] bool isNight() const noexcept;
    [[nodiscard]] bool apocalypseTriggered() const noexcept { return apocalypseTriggered_; }

    /// Progress through the current day, 0.0 .. <1.0.
    [[nodiscard]] float dayProgress01() const noexcept;

    [[nodiscard]] const ClockConfig& config() const noexcept { return config_; }

private:
    ClockConfig config_;
    Phase phase_                  = Phase::Preparation;
    std::uint32_t day_            = 1u;
    std::uint64_t msIntoDay_      = 0u;
    std::uint64_t totalActiveMs_  = 0u;
    bool apocalypseTriggered_     = false;
};

[[nodiscard]] const char* phaseName(Phase phase) noexcept;

/// "MM:SS" for HUD/debug output.
[[nodiscard]] std::string formatClock(std::uint64_t ms);

}  // namespace ld::core
