# World & Streaming Architecture

**Status:** Design only. No world code exists yet.

---

## 1. World structure

The brief requires a massive connected world with streamed regions, no feeling
of "separate tiny levels". Three nested levels:

```
World
 └── Region      (2 km x 2 km, e.g. "Downtown", "Farms")   ~12-16 total
      └── Chunk   (64 m x 64 m landscape / 32 m city block)
           └── Payload (mesh, collision, entities, loot tables)
```

Regions are a **naming, authority and art-direction boundary**, not a load
boundary. You cross between them continuously; only *chunks* stream. This is the
design answer to "without feeling trapped in separate levels".

---

## 2. Streaming model

An N-ring around the player, with three rings of fidelity:

| Ring | Radius (tier C / A) | Content | Cost |
|---|---|---|---|
| Active | 1 chunk / 2 | full geometry, collision, NPCs | high |
| Visible | 4 / 7 | geometry only, no collision, no NPC sim | medium |
| Impostor | 8 / 14 | billboard/heightfield proxy, no mesh | very low |

Outside the ring: nothing resident. World data is **regenerated from seed**, not
stored. Only *deltas* (player modifications, looted containers, destroyed
structures) are persisted, keyed by chunk id.

This is what makes "massive world" fit in 220 MB: procedural base + sparse
delta overlay.

### Delta overlay

```
baseChunk = generate(seed, regionId, chunkX, chunkZ)   // deterministic
delta     = store.lookup(chunkId)                      // may be empty
final     = apply(baseChunk, delta)
```

Persistence cost scales with *player actions*, not world size. A player who
never visits a region costs zero bytes for it.

---

## 3. Streaming budget and back-pressure

The hard rule: **never hitch for more than 2 frames.** Therefore:

- Chunk generation and mesh building are jobs on the worker pool.
- At most `K` chunk jobs in flight (`K = 2` on tier C).
- A per-frame time budget (4 ms on tier C) for integrating finished chunks.
- If the player outruns streaming, we **do not stall the frame** — we show the
  impostor ring and fade the geometry in. Visible, communicated degradation,
  which the brief explicitly permits.

Memory is the other clamp: each pool is capped. If the budget is exhausted we
drop the far ring rather than grow. A bounded world view is a design feature on
low-RAM devices.

---

## 4. Determinism

`baseChunk` must be identical for the same `(seed, region, x, z)` on every
device, or saved deltas would apply to the wrong geometry.

- Single seeded PRNG with an explicit algorithm (not `std::rand`, not
  `<random>` distribution internals, which are implementation-defined).
- Integer-only generation where possible; floats only with fixed rounding.
- **No use of hash map iteration order** in generation.
- A chunk hash test in CI: generate chunk from seed on host and on arm64 in CI,
  compare hashes. Any divergence is a build failure.

This test is cheap and catches the single most expensive class of bug in a
procedural world (save corruption caused by generation drift).

---

## 5. Floating-point precision

World coordinates span kilometres; a float32 loses centimetre precision past a few
thousand metres. Solution, standard and non-negotiable:

- The **simulation origin rebases** around the player.
- Entities store `region-relative` positions; the renderer subtracts the camera
  origin in double precision on the CPU before uploading float32.
- Player position is authoritative in **integer millimetres** in the save file.

Without this, distant geometry jitters and physics becomes unstable — a classic
open-world failure that is much cheaper to design against now.

---

## 6. Region catalogue (vertical slice first)

Phase 3 ships **one** region, not twelve. Proposed slice: `Downtown`, roughly
800 m x 800 m, containing:

- one main road, two side roads, a junction
- 6 enterable buildings (shop, pharmacy, hardware, apartment x2, garage)
- 20 street props, 3 vehicles, 8 NPCs
- working doors, one lootable container per shop

Everything else in the brief's region list is Phase 10 content scaling, and
pretending otherwise would be dishonest about scope.

---

## 7. Regions listed in the brief

Tracked here so nothing is silently dropped from scope:

| Region | Phase | Status |
|---|---|---|
| Downtown / urban | 3 (slice) | planned |
| Residential | 10 | planned |
| Commercial district | 10 | planned |
| Industrial / warehouse | 10 | planned |
| Rural villages / farms | 10 | planned |
| Forests / mountains | 10 | planned |
| Rivers / lakes / dams | 10 | planned |
| Highways / bridges / tunnels | 10 | planned |
| Hospitals / schools / offices / research | 10 | planned |
