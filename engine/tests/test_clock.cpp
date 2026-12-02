// Unit tests for ld::core::RunClock.
//
// These encode the brief's time rules as executable contracts:
//   * 5 preparation days x 20 active minutes = 100 active minutes
//   * apocalypse triggers exactly once, after the 5th day
//   * one post-apocalypse day = 30 active minutes, last 10 of which is night
//   * the clock only moves when the game advances it (no wall clock)
//   * a restored snapshot resumes the exact remaining time

#include "ld/core/time.hpp"

#include "test_framework.hpp"

#include <cstdio>
#include <string>

using ld::core::ClockSnapshot;
using ld::core::Phase;
using ld::core::RunClock;

constexpr std::uint64_t kSec = 1000u;
constexpr std::uint64_t kMin = 60u * kSec;

LD_TEST(testDefaultsMatchBrief) {
    RunClock clock;
    CHECK(clock.config().prepDays == 5u);
    CHECK(clock.config().prepDayMs == 20u * kMin);
    CHECK(clock.config().prepTotalMs() == 100u * kMin);   // 100 active minutes
    CHECK(clock.config().postDayMs == 30u * kMin);
    CHECK(clock.config().postNightMs == 10u * kMin);
    CHECK(clock.config().valid());
    CHECK(clock.phase() == Phase::Preparation);
    CHECK(clock.day() == 1u);
    CHECK(clock.prepRemainingMs() == 100u * kMin);
}

LD_TEST(testClockDoesNotMoveWithoutAdvance) {
    RunClock clock;
    // Simulating: app closed, suspended, process killed. Nothing calls advance.
    for (int i = 0; i < 1000; ++i) {
        (void)clock.snapshot();
    }
    CHECK(clock.msIntoDay() == 0u);
    CHECK(clock.totalActiveMs() == 0u);
    CHECK(clock.prepRemainingMs() == 100u * kMin);

    clock.advanceActive(0u);
    CHECK(clock.totalActiveMs() == 0u);
}

LD_TEST(testPreparationDaysRoll) {
    RunClock clock;
    const std::uint64_t dayLen = clock.config().prepDayMs;

    clock.advanceActive(dayLen / 2u);
    CHECK(clock.day() == 1u);
    CHECK(clock.phase() == Phase::Preparation);

    // Half a day more: exactly one day complete.
    clock.advanceActive(dayLen / 2u);
    CHECK(clock.day() == 2u);
    CHECK(clock.msIntoDay() == 0u);
    CHECK(clock.phase() == Phase::Preparation);

    // Overshoot the boundary: leftover time must carry into the new day.
    clock.advanceActive(dayLen + kMin);
    CHECK(clock.day() == 3u);
    CHECK(clock.msIntoDay() == kMin);
    CHECK(clock.prepRemainingMs() == 100u * kMin - (2u * dayLen + kMin));
}

LD_TEST(testApocalypseTriggersExactlyOnce) {
    RunClock clock;
    CHECK(!clock.apocalypseTriggered());

    const std::uint64_t total = clock.config().prepTotalMs();  // 100 minutes

    clock.advanceActive(total - kSec);
    CHECK(clock.phase() == Phase::Preparation);
    CHECK(!clock.apocalypseTriggered());
    CHECK(clock.prepRemainingMs() == kSec);

    clock.advanceActive(kSec);
    CHECK(clock.phase() == Phase::Apocalypse);
    CHECK(clock.apocalypseTriggered());
    CHECK(clock.prepRemainingMs() == 0u);
    CHECK(clock.day() == 1u);

    // Continuing to advance must not re-trigger or reset the flag.
    clock.advanceActive(kMin);
    CHECK(clock.apocalypseTriggered());
    CHECK(clock.day() == 1u);
}

LD_TEST(testTotalActiveTimeIsExact) {
    RunClock clock;
    std::uint64_t expected = 0u;
    for (int i = 0; i < 500; ++i) {
        const std::uint64_t dt = 16u + (static_cast<std::uint64_t>(i) % 7u);
        clock.advanceActive(dt);
        expected += dt;
    }
    CHECK(clock.totalActiveMs() == expected);
}

LD_TEST(testNightWindow) {
    RunClock clock;
    clock.advanceActive(clock.config().prepTotalMs());  // enter apocalypse
    CHECK(clock.phase() == Phase::Apocalypse);
    CHECK(!clock.isNight());
    CHECK(clock.day() == 1u);

    const std::uint64_t dayLen = clock.config().postDayMs;    // 30 min
    const std::uint64_t nightLen = clock.config().postNightMs; // 10 min
    const std::uint64_t nightStart = dayLen - nightLen;        // 20 min

    clock.advanceActive(nightStart - 1u);
    CHECK(!clock.isNight());

    clock.advanceActive(1u);
    CHECK(clock.isNight());

    clock.advanceActive(nightLen / 2u);
    CHECK(clock.isNight());

    // Cross into the next day.
    clock.advanceActive(nightLen - (nightLen / 2u));
    CHECK(clock.day() == 2u);
    CHECK(!clock.isNight());
    CHECK(clock.msIntoDay() == 0u);
}

LD_TEST(testRestoreResumesExactRemainingTime) {
    RunClock original;
    original.advanceActive(3u * kMin + 1234u);
    const ClockSnapshot saved = original.snapshot();

    // Simulate a fresh process after the app was killed.
    RunClock resumed;
    CHECK(resumed.restore(saved));
    CHECK(resumed.snapshot() == saved);
    CHECK(resumed.prepRemainingMs() == original.prepRemainingMs());
    CHECK(resumed.totalActiveMs() == original.totalActiveMs());
    CHECK(resumed.day() == original.day());
    CHECK(resumed.msIntoDay() == original.msIntoDay());

    // Both clocks evolve identically from here.
    resumed.advanceActive(2u * kMin);
    original.advanceActive(2u * kMin);
    CHECK(resumed.snapshot() == original.snapshot());
}

LD_TEST(testRestoreRejectsCorruptSnapshots) {
    const ClockSnapshot good = RunClock{}.snapshot();

    RunClock clock;
    {
        ClockSnapshot s = good;
        s.day = 0u;
        CHECK(!clock.restore(s));
    }
    {
        ClockSnapshot s = good;
        s.phase = Phase::Preparation;
        s.day = 6u;  // only 5 preparation days exist
        CHECK(!clock.restore(s));
    }
    {
        ClockSnapshot s = good;
        s.msIntoDay = clock.config().prepDayMs;  // must be < day length
        CHECK(!clock.restore(s));
    }
    {
        ClockSnapshot s = good;
        s.phase = Phase::Apocalypse;
        s.msIntoDay = clock.config().postDayMs;
        CHECK(!clock.restore(s));
    }
    // A rejected restore must not have mutated the clock.
    CHECK(clock.snapshot() == good && clock.phase() == Phase::Preparation);
}

LD_TEST(testLargeDeltaSpansMultipleDays) {
    RunClock clock;  // default 20 minute prep days
    clock.advanceActive(clock.config().prepTotalMs() + clock.config().postDayMs * 2u + 5u * kMin);
    CHECK(clock.phase() == Phase::Apocalypse);
    CHECK(clock.day() == 3u);
    CHECK(clock.msIntoDay() == 5u * kMin);
}

LD_TEST(testFormatting) {
    CHECK(ld::core::formatClock(0u) == "00:00");
    CHECK(ld::core::formatClock(59u * kSec) == "00:59");
    CHECK(ld::core::formatClock(2u * kMin + 5u * kSec) == "02:05");
    CHECK(ld::core::formatClock(100u * kMin) == "100:00");  // prep budget is 100 min
}
