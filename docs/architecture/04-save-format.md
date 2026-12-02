# Save Format

**Status:** implemented in Phase 0 (`engine/core/src/save.cpp`), verified by 13
tests. This document describes what the code actually does.

---

## 1. Guarantees

The brief's requirements, and how each is met:

| Requirement | Mechanism | Test |
|---|---|---|
| Atomic write | temp file → verify → `rename` | `testNoTempFilesLeftBehind` |
| Integrity check | CRC-32 over payload | `testSaveFileEnvelope` |
| Rotating backups | 3 backup slots, rotate on save | `testRotationIsBounded` |
| Survive crash mid-save | live untouched until rename succeeds | `testCorruptLiveFallsBackToBackup` |
| Versioned schema | `formatVersion` + `schemaVersion` fields | `testVersionFence` |
| Never reset on app close | clock stores active time only | `testPausedClockSurvivesProcessDeath` |

---

## 2. Byte layout

All integers little-endian. Fixed layout, no padding, no struct memcpy — the
format must be identical on arm64, x86_64 and host.

```
offset  size  field
0       4     magic          0x5359444E  ("NDYS" little-endian)
4       2     formatVersion  1
6       2     schemaVersion  1
8       4     payloadSize
12      N     payload
12+N    4     crc32(payload)
```

Anything else — trailing bytes, wrong magic, size mismatch, CRC mismatch — is
rejected as `Corrupt`. A save file must be exactly what we wrote.

### Payload (schema 1)

```
str    runId
u64    worldSeed
u8     phase            (0 = preparation, 1 = apocalypse)
u32    day
u64    msIntoDay
u64    totalActiveMs
bytes  worldBlob        (reserved; opaque to Phase 0)
```

`str`/`bytes` are length-prefixed `u32`. `f32` is bit-cast, never text, so
floats round-trip exactly.

---

## 3. Rotation

```
save():
  slot3 <- slot2
  slot2 <- slot1
  slot1 <- slot0
  slot0 <- new payload      (atomic)
```

`load()` tries slot0, then slot1..slot3. The first file that passes CRC and
range validation wins. Corrupt live file ⇒ we load the previous one and report
which slot was used (`lastLoadedSlot()`), so the UI can tell the player rather
than silently pretending nothing happened.

**Rotation never blocks a save.** If a rename fails, we log and continue to the
atomic write of the live file.

---

## 4. Migration policy

`formatVersion` bumps when the *container* changes (never, ideally).
`schemaVersion` bumps when the *payload* changes.

Rules:
1. A save with `schemaVersion > kPlayableSchemaMax` is **refused**
   (`VersionTooNew`), never partially parsed. Refusing is recoverable;
   misreading a future save is not.
2. Every schema bump ships a migration function plus a golden-file fixture of
   the *old* format, kept forever in `engine/tests/fixtures/`.
3. Migrations are forward-only and run on load, then re-save to the new schema.

Phase 0 ships schema 1 and no migrations. The fixtures directory will be created
with the first bump rather than now, because an empty fixture folder tests
nothing.

---

## 5. What is deliberately not stored

- Absolute file paths or device identifiers.
- Wall-clock timestamps used for gameplay logic.
- The full base chunk data (regenerated from `worldSeed`).
- Anything derivable: if it can be recomputed from seed + deltas, it is not
  saved. Smaller saves, and less state to corrupt.

---

## 6. Permadeath interaction

The save layer has no notion of death. Death is a **game-state transition**:

```
player dies
  └── game marks run complete (settled), UI shows explicit confirmation
       └── only on confirm: clear slots, mint new runId + worldSeed
```

Because clearing is a separate, explicit step, an app crash can never be
misinterpreted as death, and death can never be silently skipped. Both
directions of the brief's requirement are preserved by keeping the decision out
of the IO layer.
