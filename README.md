# LAST DAYS

An offline-first, native Android open-world survival game written in C++ with a
custom framework and renderer. No game engine.

**Current state: Phase 0 — foundation.** The run clock and the save system are
implemented and tested. There is **no renderer, no world and no gameplay yet.**

---

## Verifying the current state yourself

Requirements: any Linux/macOS host, a C++20 compiler, CMake 3.20+, Ninja.

```bash
cmake -S engine -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

Expected output ends with:

```
140 checks, 0 failures
RESULT: PASS
```

With sanitizers (recommended):

```bash
cmake -S engine -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DLD_SANITIZE=ON
cmake --build build-asan && ./build-asan/ld_tests
```

---

## What exists today

| Module | Status | Tests |
|---|---|---|
| `ld::core::RunClock` — run clock, phases, day/night | **implemented** | 10 tests |
| `ld::core` save — CRC, atomic write, rotating backups, version fence | **implemented** | 13 tests |
| `ld::core` byte serialisation, bounds-checked reads | **implemented** | included above |
| Test harness (dependency-free) | **implemented** | — |
| Host build + CI | **working** | GitHub Actions |
| Renderer | design only | — |
| World streaming | design only | — |
| Gameplay | not started | — |

Total: 23 test cases, 140 checks, passing under ASan/UBSan with
`-Wall -Wextra -Wconversion -Werror`.

### The two rules the clock enforces

1. **The run clock advances only through active gameplay.** It never reads the
   system clock, so closing, suspending or killing the app cannot advance or
   drift in-game time. Resume restores the exact remaining time.
2. **A crash can never cost you a run.** Saves are written atomically with a CRC
   and three rotating backups; a corrupt live save falls back to the newest
   intact backup automatically.

Both are covered by tests, not just documented.

---

## Architecture

Start here:

- [`docs/architecture/01-overview.md`](docs/architecture/01-overview.md) — constraints, module map, memory budget
- [`docs/architecture/02-renderer.md`](docs/architecture/02-renderer.md) — GLES 3.0 decision, why Vulkan is deferred
- [`docs/architecture/03-world-streaming.md`](docs/architecture/03-world-streaming.md) — chunk ring, deltas, determinism
- [`docs/architecture/04-save-format.md`](docs/architecture/04-save-format.md) — byte layout, rotation, migration
- [`docs/architecture/05-dependencies-and-licenses.md`](docs/architecture/05-dependencies-and-licenses.md) — every dependency and its licence
- [`docs/architecture/06-decisions.md`](docs/architecture/06-decisions.md) — decision log with reopen triggers
- [`docs/capability-assessment.md`](docs/capability-assessment.md) — measured tooling limits

### Design principle: host-first

`engine/core` never includes Android or graphics headers. World generation,
economy, survival, save logic and pathfinding are developed and tested on the
host in milliseconds. Android is a backend, not the foundation.

This is forced by measured reality: the development sandbox has **no Android SDK
or NDK**, and a CI emulator **failed to boot** on two attempts. Host-first is
what keeps the project verifiable between device tests.

---

## Building for Android

Android compilation happens in **GitHub Actions**, using the NDK already
installed on the runner. See [`.github/workflows/build.yml`](.github/workflows/build.yml).

- `host-tests` — builds and tests on Linux, plus a sanitizer run
- `android-cross` — cross-compiles `engine_core` for `arm64-v8a` with NDK clang

APKs will be distributed as GitHub **Releases**. CI logs and artifacts are not
reachable from the development sandbox, so workflows report results through
check-run annotations.

---

## Testing policy

The brief's definition of done is enforced:

> A feature is done only when source files exist, the project builds, the feature
> runs, and a test or reproducible manual test verifies it.

Consequently:

- Logic is verified on the host, in CI, on every push.
- **Nothing is claimed to work on a real Android device until it has run on one.**
  I have no device and no working emulator, so device behaviour is reported as
  unverified, always.
- Build/test results in this repository are copied from actual runs.

---

## Roadmap

| Phase | Scope | Status |
|---|---|---|
| 0 | Clock, save, test harness, host build, CI | **done** |
| 1 | Platform layer (window/input/assets), Android shell, memory tracking | next |
| 2 | Renderer: command lists, CPU rasterizer, GLES backend | planned |
| 3 | World: chunks, streaming ring, one Downtown slice | planned |
| 4 | Entity store, cameras (first/third person), UI | planned |
| 5 | Survival stats, weather, day cycle | planned |
| 6 | NPCs, shops, economy | planned |
| 7 | Audio, atmosphere | planned |
| 8 | Zombies, combat, vehicles | planned |
| 9 | Base building | planned |
| 10 | Content scale-out, performance, release | planned |

Scope note: the full brief describes a multi-year studio project. This roadmap
targets a **coherent, playable vertical slice** with correct systems, not a
finished commercial open-world game.

---

## Licences

Runtime dependencies shipped in the APK: currently **none** — Phase 0 is pure
C++ standard library. Every adopted dependency and every asset must be recorded
in [`docs/architecture/05-dependencies-and-licenses.md`](docs/architecture/05-dependencies-and-licenses.md)
with its licence before it enters the build.
