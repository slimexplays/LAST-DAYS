# Phase 0 — Foundation

**Status: complete and verified.**
Every number below is copied from an actual run, not estimated.

---

## Files created

| File | Purpose |
|---|---|
| `engine/core/include/ld/core/time.hpp` | `RunClock` interface, `ClockConfig`, `ClockSnapshot` |
| `engine/core/src/time.cpp` | clock implementation |
| `engine/core/include/ld/core/bytes.hpp` | CRC-32, `ByteWriter`, `ByteReader` |
| `engine/core/src/bytes.cpp` | serialisation implementation |
| `engine/core/include/ld/core/save.hpp` | save envelope, `RunState`, `SaveManager` |
| `engine/core/src/save.cpp` | atomic write, rotation, integrity, version fence |
| `engine/tests/test_framework.hpp` | dependency-free test harness |
| `engine/tests/test_main.cpp` | harness entry point |
| `engine/tests/test_clock.cpp` | 10 clock tests |
| `engine/tests/test_save.cpp` | 13 save tests |
| `engine/CMakeLists.txt` | host + Android build definition |
| `.github/workflows/build.yml` | CI: host tests, sanitizers, NDK cross-compile |
| `docs/architecture/*.md` | six architecture documents |
| `README.md` | project state, verified build instructions |

Deleted: the three temporary capability-probe workflows from the investigation
phase. Their findings are recorded in `docs/capability-assessment.md`.

---

## Build commands

```bash
cmake -S engine -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

## Expected output

```
1/1 Test #1: ld_tests .........................   Passed    0.00 sec
100% tests passed out of 1
```

Running the binary directly additionally prints:

```
running 23 test cases
...
140 checks, 0 failures
RESULT: PASS
```

---

## Tests

**23 test cases, 140 checks, 0 failures.** Clean under ASan + UBSan.
Built with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
-Wcast-qual -Wundef -Wnon-virtual-dtor -Wold-style-cast -Werror`.

Clock coverage (`test_clock.cpp`):

1. defaults match the brief (5 x 20 min = 100 min, 30 min days, 10 min night)
2. clock frozen unless explicitly advanced
3. preparation days roll, remainder carries
4. apocalypse triggers exactly once
5. total active time accumulates exactly
6. night is the final 10 minutes
7. restore resumes exact remaining time
8. restore rejects corrupt/out-of-range snapshots
9. large frame delta spanning days stays consistent
10. `formatClock` rendering

Save coverage (`test_save.cpp`):

1. CRC-32 matches the canonical `"123456789"` vector (`0xCBF43926`)
2. byte writer/reader round trip
3. reader is bounds-checked, never over-reads
4. save envelope round trip and tamper rejection
5. `RunState` round trip
6. `RunState` rejects out-of-range clock
7. save/load round trip
8. no `.tmp` files left behind
9. corrupt live save falls back to backup
10. all-corrupt slots report `Corrupt`
11. version fence refuses newer saves
12. rotation bounded to 3 backups
13. paused clock survives process death

### Bugs the tests caught during this phase

Both were real defects in my first implementation, found by tests and fixed:

1. **Lost carry-over time at the apocalypse transition.** The first version
   zeroed `msIntoDay` when switching phase, silently discarding up to a frame's
   worth of elapsed time. Caught by `testLargeDeltaSpansMultipleDays`.
2. **`formatClock` wrapped minutes at 100.** The 100-minute preparation budget
   rendered as `"00:00"`. Caught by `testFormatting`.

---

## CI verification (actual)

Run on `arena/d24143a7-last-days`, both jobs green:

| Job | Result | Annotation |
|---|---|---|
| `host build + unit tests` | success | `Sanitizers: rc=0 \| 140 checks, 0 failures` |
| `NDK cross-compile (arm64-v8a)` | success | `NDK: 27.3.13750724`, `AndroidCross: OK ... bytes=1225118` |

So `engine_core` genuinely compiles for both host and `arm64-v8a` Android.

---

## Known limitations

- **No Android device or emulator has run any of this.** The clock and save
  logic are verified on the host only. Anything depending on Android
  filesystem behaviour (`fsync` semantics, scoped storage) is unverified on
  device.
- **`fs::rename` atomicity** is guaranteed within one filesystem on POSIX. On
  Android, the app's internal storage is a single filesystem, so this holds —
  but it is not yet tested on device.
- **No `fsync` call.** The write path flushes the stream and verifies by
  re-reading, which catches truncation but not a power loss that discards the
  page cache. Phase 1 adds `fsync` via a platform file abstraction.
- **No schema migrations exist yet** (only schema 1). The migration path is
  designed but unbuilt, deliberately, since there is nothing to migrate.
- **`worldBlob` is a reserved opaque field.** It saves bytes but no world state
  exists yet; it must not be mistaken for implemented world persistence.
- **Clock has no notion of in-game time of day beyond night/day**; hours,
  sun angle and NPC schedules arrive in Phase 5.

---

## Next phase — 1: Platform layer

Scope:
1. `platform` interfaces: `IWindow`, `IInput`, `IClock`, `IAssetSource`, `IFileSystem`.
2. `platform_host`: null backend so everything stays testable headlessly.
3. `platform_android`: NativeActivity + EGL/GLES2 context with `android_main`.
4. `IFileSystem` with `fsync` and atomic rename, replacing the direct
   `std::filesystem` use in `SaveManager` (keeps `core` free of OS assumptions).
5. Allocation tracking: fail CI if a test exceeds the documented memory budget.
6. First real APK that opens a window and presents a cleared frame, built by
   `build.yml` and published to Releases.

Exit criteria: CI publishes an APK; the host backend runs the same app loop
headlessly in tests; allocation budget is enforced.
