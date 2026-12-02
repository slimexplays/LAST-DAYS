# LAST DAYS — Architecture Overview

**Version:** 0.1 (Phase 0)
**Status:** Design of record for the foundation. Will change as phases land; every
change is recorded in [`06-decisions.md`](06-decisions.md).

---

## 1. Non-negotiable constraints

These come from the brief and from measured tooling limits, not preference.

| Constraint | Source | Consequence |
|---|---|---|
| Native Android, custom C++ framework | brief | No engine dependency, ever |
| No game engine | brief | Renderer, ECS, streaming written here |
| ₹0 budget | brief | Only free/permissive deps, each documented |
| 3 GB RAM floor, 30 FPS target | brief | Explicit memory ceilings, streaming, pooling |
| Offline-first, single-player | brief | No server, no network requirement |
| Clock pauses when app is not foreground | brief | Clock is a pure function of *active* time |
| Permadeath, never lose a run to a crash | brief | Atomic save + rotating backups |
| Android SDK/NDK unavailable in agent sandbox | **measured** | All Android compilation happens in GitHub Actions |
| No device and no working emulator | **measured** | Logic is host-tested; device behaviour is user-tested |

The last two are the most important architectural facts in this document. They
are the reason the codebase is split the way it is.

---

## 2. The central architectural decision: host-first, device-last

Every module is written so it compiles and runs **on the host** with no Android
headers, no GPU and no emulator. Android is a *backend*, not the foundation.

```
                 ┌──────────────────────────────────────────┐
                 │  engine/core   (portable C++20)          │
                 │  time · save · world · economy · combat  │
                 │  NO Android headers. NO graphics APIs.   │
                 │  Compiles for host AND for NDK.          │
                 └───────────────┬──────────────────────────┘
                                 │ depends on
                 ┌───────────────▼──────────────────────────┐
                 │  engine/platform  (thin interfaces)      │
                 │  IWindow · IInput · IClock · IAssetSource│
                 └───────────────┬──────────────────────────┘
              ┌──────────────────┴───────────────────┐
     ┌────────▼────────┐                  ┌─────────▼─────────┐
     │ platform_host   │                  │ platform_android  │
     │ null backend    │                  │ NativeActivity    │
     │ for tests/CI    │                  │ EGL + GLES        │
     └─────────────────┘                  └───────────────────┘
```

**Why this matters:** the measured sandbox cannot build Android locally and the
CI emulator does not boot. Host-first means 90% of the work — world generation,
economy, survival timers, save logic, pathfinding — is developed and verified in
seconds locally, and only the thin Android shell needs a device run. It is the
difference between a project I can actually drive and one that stalls waiting on
device feedback.

---

## 3. Module plan

Each module is a separate CMake target with its own headers, so include
violations are compile errors rather than conventions.

| Module | Responsibility | Depends on | Phase |
|---|---|---|---|
| `core` | run clock, RNG, save I/O, fixed-step scheduler, math | — | **0 ✅** |
| `world` | chunk gen, streaming ring, LOD, regions | core | 3 |
| `render` | renderer interface, command lists, host raster, GLES backend | core | 2 |
| `platform` | window/input/asset/clock interfaces | core | 1 |
| `entity` | entity store, components, spatial index | core | 4 |
| `ai` | behaviour trees, schedules, pathfinding | entity | 6/8 |
| `economy` | shops, stock, pricing, supply | core | 6 |
| `survival` | status simulation, temperature, weather | core | 5/7 |
| `build` | structural placement, sockets, integrity | world | 9 |
| `ui` | immediate-mode UI, touch layout, safe areas | platform | 4 |
| `audio` | decoding + mixer | platform | 7 |
| `game` | glue: app state machine, wiring | all | 4+ |
| `platform_android` | NativeActivity + EGL/GLES/Audio backend | platform | 1 |
| `platform_host` | headless/null backend | platform | **0 ✅** |

---

## 4. Threading model

Target devices are 4-8 cores with aggressive thermal throttling. The model is
deliberately conservative:

- **Main thread:** input → fixed-step simulation → render command build → submit.
- **Worker pool (N = clamp(cores-1, 1, 3)):** chunk generation, mesh building,
  pathfinding jobs. Bounded job queue; no unbounded task spawning.
- **IO thread:** async asset streaming and save writes.
- **No thread owns game state.** Workers produce immutable results handed back
  through double-buffered "completed work" queues.

Rationale: on a 3 GB device, a runaway worker pool is an OOM kill, not a stutter.
The pool never exceeds 3 workers regardless of core count.

---

## 5. Memory budget

Design ceiling for a 3 GB device. Android itself plus our process must coexist;
we budget a **900 MB** hard ceiling for the game process, leaving headroom for
the OS and GPU driver.

| Pool | Budget | Notes |
|---|---|---|
| Renderer | 250 MB | streaming textures, ASTC/ETC2 compressed |
| World data | 220 MB | active region ring only, never whole world |
| Meshes/geometry | 150 MB | chunk meshes pooled by size class |
| Entities + AI | 80 MB | capped active NPC count, cheap distant sim |
| Audio | 40 MB | streamed, not resident |
| UI + misc | 40 MB | |
| **Headroom** | **120 MB** | fragmentation and transient peaks |

Every pool allocates once at startup and is **capped**; exceeding a pool is a
logged, tested condition, not an out-of-memory crash. Phase 1 adds an
allocation-tracking harness so this table is enforced by CI rather than
aspiration.

---

## 6. Scale model

Device tiering drives settings, not a promise that every phone runs the game.

| Tier | RAM | Cores | Target | Draw distance | Zombie cap |
|---|---|---|---|---|---|
| A | ≥6 GB | ≥8 | 30 FPS high | far | high |
| B | 4 GB | 6-8 | 30 FPS medium | medium | medium |
| C | 3 GB *(minimum)* | 4-6 | 30 FPS low | near | low |
| D | <3 GB | <4 | **unsupported** | — | — |

The 3GB floor is a support boundary, stated up front, not a performance
guarantee. Settings auto-select from a device probe and remain user-overridable.

---

## 7. Time model (implemented in Phase 0)

Two independent notions of time, and conflating them is the classic bug this
project must avoid.

1. **Active gameplay time** — advances only when the game is running in the
   foreground. Sources: the frame loop's dt. Drives the run clock, survival
   stats, NPC schedules, weather.
2. **Wall-clock time** — never consulted for gameplay. Used only for log
   timestamps and file mtimes.

`RunClock` (`core/include/ld/core/time.hpp`) holds only active time and is
advanced explicitly. Closing the app cannot advance the clock because nothing
calls `advanceActive()` while paused. This is enforced by construction and by
`testClockDoesNotMoveWithoutAdvance`.

---

## 8. Fixed-step simulation

Simulation runs at a fixed 30 Hz step with an accumulator, decoupled from
render. Rationale: deterministic replay, stable physics, and reproducible tests
across devices of wildly different frame rates.

```
accumulator += frameDt (clamped to 250 ms to survive process suspension)
while (accumulator >= step) { simulate(step); accumulator -= step; }
render(alpha = accumulator / step)
```

The clamp is critical: a phone backgrounded for an hour must not return and
attempt 108,000 catch-up steps. Time while suspended is simply not counted,
which is exactly the brief's pause requirement.

---

## 9. What Phase 0 verifiably ships

| Item | Evidence |
|---|---|
| `RunClock` with brief-accurate durations | 10 tests, 60 checks |
| Deterministic save with CRC + atomic write | 13 tests, 80 checks |
| Rotating 3-slot backups, corrupt fallback | `testCorruptLiveFallsBackToBackup` |
| Versioned save schema + fence | `testVersionFence` |
| Warning-clean build (`-Wconversion -Werror`) | CI + local |
| ASan/UBSan clean | local run, 140 checks |
| Signed APK from CI | release `probe-3` |

Phase 0 does **not** ship a renderer, world, or gameplay. That is Phase 1-3.
