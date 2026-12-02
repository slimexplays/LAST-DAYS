# Decision Log

Every architectural decision that is expensive to reverse, what it cost, and the
signal that would reopen it. Newest first.

---

## D-007 — Test harness is hand-written, not a framework

**Date:** Phase 0
**Decision:** ~100-line registrar in `engine/tests/test_framework.hpp` instead of
GoogleTest/Catch2.
**Why:** ₹0 budget, zero dependency obligation, and the harness is genuinely
small enough to own. 140 checks across 23 tests run in <10 ms.
**Cost:** no matchers, no fixtures, no parameterised tests. Acceptable at this
scale; revisit only if test boilerplate starts dominating.
**Reopen if:** we need mocking or property-based testing.

---

## D-006 — Save files store active time only, never wall-clock

**Date:** Phase 0
**Decision:** `RunClock` advances exclusively via `advanceActive(dt)`. No system
clock is ever consulted for gameplay.
**Why:** the brief requires the clock to freeze on close/suspend/kill and resume
exactly. Making "pause" a *structural* property rather than a flag means a
missed pause call cannot cause drift — which is the usual failure mode.
**Cost:** nothing.
**Reopen if:** we ever want offline progression — which the brief forbids.

---

## D-005 — Rotation happens before the atomic write

**Date:** Phase 0
**Decision:** On save, shift slot2→3, slot1→2, slot0→1, then atomically write slot0.
**Why:** guarantees at least three historical copies survive a crash at any point.
**Cost:** a crash between rotation and write leaves slot0 missing; load falls
through to slot1. **Verified** by `testCorruptLiveFallsBackToBackup`.
**Reopen if:** save size grows enough that 4 copies on disk matters.

---

## D-004 — OpenGL ES 3.0 first, Vulkan deferred behind an interface

**Date:** Phase 0
**Decision:** GLES 3.x is the first backend. Renderer is abstracted so a Vulkan
backend can be added without touching gameplay.
**Why:** the support floor is 3 GB devices, exactly where Vulkan driver quality
is least reliable. Bring-up risk, not ideology, decides this.
**Cost:** higher per-draw-call CPU overhead; mitigated by batching and a 250
draw-call budget.
**Reopen if:** device profiling shows CPU-bound submission on tier A/B.

---

## D-003 — Host-first, device-last module split

**Date:** Phase 0
**Decision:** `engine/core` never includes Android or graphics headers and must
compile and test on the host.
**Why:** **measured** sandbox limits — no Android SDK/NDK locally, and the CI
emulator failed to boot twice. Host-first is the only arrangement where gameplay
logic is verifiable at seconds-per-iteration.
**Cost:** a platform abstraction layer and some indirection.
**Reopen if:** we obtain a reliable emulator or device lab.

---

## D-002 — All Android compilation in GitHub Actions

**Date:** Phase 0
**Decision:** CI builds all APKs. Releases are the binary distribution channel.
**Why:** verified — `dl.google.com`, Maven and Gradle hosts are unreachable from
the sandbox; a full signed APK was built and published successfully from CI.
**Cost:** 1-3 minutes per APK build; CI cannot be debugged from local logs, so
workflows must self-report via `::notice::` annotations.
**Reopen if:** Android toolchain becomes network-reachable.

---

## D-001 — C++20, no exceptions or RTTI in engine code paths

**Date:** Phase 0
**Decision:** C++20; engine code avoids exceptions and RTTI (build flags to
enforce this land in Phase 1).
**Why:** smaller binaries, no unwind tables on the hot path, and error handling
that survives `-fno-exceptions` for a leaner NDK build.
**Cost:** explicit error types (`IoResult`) everywhere instead of throwing.
**Reopen if:** a library we adopt requires RTTI.

---

## Open questions

| # | Question | Blocking? | Phase |
|---|---|---|---|
| Q-1 | Can a CI emulator be made to boot reliably? | no | 2 |
| Q-2 | Minimum supported GLES level on the 3 GB tier? | no | 2 |
| Q-3 | Is a vehicle physics middleware worth the budget hit? | no | 8 |
| Q-4 | Save compression needed once world deltas grow? | no | 5 |
