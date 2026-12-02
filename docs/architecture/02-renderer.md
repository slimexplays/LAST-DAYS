# Renderer Architecture

**Status:** Design only. **No renderer code exists yet.** Nothing in this
document has been benchmarked on a device. It is a plan with explicit
assumptions, and the assumptions are labelled as such.

---

## 1. API decision: OpenGL ES 3.0 primary, Vulkan deferred

The brief asks to evaluate Vulkan vs OpenGL ES and keep a fallback path. The
evaluation below is reasoning from platform facts, not measurement — I have no
GPU in this environment and cannot profile either API.

| Criterion | OpenGL ES 3.0 | Vulkan |
|---|---|---|
| Minimum device coverage | ~100% of 3 GB+ devices | ~85-90%; needs 1.1 drivers, patchy on old low-end |
| Driver quality on cheap SoCs | mature, well-trodden | variable; some vendors ship broken 1.1 drivers |
| Bring-up time from zero | days | weeks |
| Draw-call overhead | higher | much lower |
| Explicit control (memory, barriers) | poor | excellent |
| Debuggability without a device | moderate | hard |

**Decision: ship GLES 3.0 first.** Rationale: the target is the 3 GB floor,
which is precisely the segment where Vulkan driver quality is weakest and where
bring-up risk is highest. A custom GLES 3.x renderer with instancing, VAOs,
UBOs and texture arrays is entirely capable of 30 FPS on tier C hardware at low
draw distance.

**Fallback path:** the renderer is defined behind an abstract interface
(`render/include/ld/render/device.hpp`) and the rest of the engine only ever
sees command lists. That means a Vulkan backend can be added later *without
touching gameplay*. The abstraction is the fallback strategy; Vulkan is not
committed to until we have measurements on tier A/B.

**Revisit trigger:** once device telemetry shows we are CPU-bound on draw-call
submission rather than GPU-bound on fill rate, Vulkan becomes worth the cost.
Not before.

---

## 2. Verification strategy without a GPU

This is the part that makes the renderer developable at all given the sandbox
has no EGL, no `/dev/dri`, no display.

**Two-backend design:**

1. `render_host` — a CPU rasterizer that consumes the exact same render command
   lists and writes PNG frames. Runs in the sandbox in seconds.
2. `render_gles` — the GPU backend, verified on device.

Both consume the same `RenderList`, so a scene is authored once and can be
rasterized on the host for automated image diffing. Shading, culling and
transform bugs surface in CI without touching a phone.

**Honest limits of this approach:** a CPU rasterizer proves *geometry and shader
logic*, not *GPU driver behaviour, fill-rate cost, bandwidth, or thermal
throttling*. Those remain device-only questions. It is a strong safety net, not
a substitute for testing on a phone.

```mermaid
flowchart LR
    scene[Scene + Camera] --> build[Build RenderList]
    build --> host[CPU Rasterizer]
    build --> gles[GLES Backend]
    host --> png[PNG frame]
    gles --> screen[Device screen]
    png --> diff[CI image diff vs reference]
```

---

## 3. Frame structure

```
begin frame
  ├── cull: frustum + occlusion (hardware query if available)
  ├── sort: opaque front-to-back, transparent back-to-front, state batching
  ├── shadow pass (low-res cascade, tier B/C: none or single 1024 map)
  ├── opaque pass  (instanced, material-batched)
  ├── sky / atmosphere (cheap scatter approximation, no volumetric raymarch)
  ├── transparent pass (water, glass, particles)
  ├── UI pass (atlas-batched, no per-widget draw calls)
  └── submit
```

Target: **≤ 250 draw calls/frame** on tier C. That is the concrete budget that
drives batching decisions, not a vague "few draw calls".

---

## 4. Format and asset decisions

| Concern | Decision | Reason |
|---|---|---|
| Texture compression | ASTC 4x4/6x6 primary, ETC2 fallback | ASTC supported by modern mid-range; ETC2 is the guaranteed floor |
| Vertex format | packed, 16-byte stride typical | bandwidth on mobile is the binding constraint |
| Shadows | single cascade 1024² on tier C, 2-3 on A/B | shadow maps are the usual mobile FPS killer |
| Post-processing | none on tier C; optional bloom/vignette A/B | avoids full-screen passes on weak GPUs |
| Draw distance | tiered fog cut-off, not pop-in | hides streaming seams and cuts overdraw |
| MSAA | off; use FXAA-style cheap edge filter if needed | MSAA is expensive on many mobile GPUs |

---

## 5. What is explicitly rejected

Recorded so it is not re-litigated every phase:

- **Deferred shading** — bandwidth-prohibitive on 3 GB devices.
- **Clustered forward+** — Phase 3 at the earliest, and only if light counts
  justify it. Plain forward with a small light list is enough for the slice.
- **Volumetric fog/light shafts** — a full-screen raymarch per pixel is a
  non-starter at 3 GB.
- **Real-time GI** — static baked AO into vertex colour only.
- **High-poly hero assets** — the art direction is "balanced realism", and the
  budget is the constraint that defines it.

---

## 6. Measurement plan (what would change this design)

Every claim above is a hypothesis until measured. The renderer phase must
produce, on real hardware:

1. Frame time breakdown per pass on at least one tier-C device.
2. GPU vs CPU bound determination.
3. Draw-call count and texture bandwidth per frame.
4. Thermal throttling curve over a 20-minute session.

If those show CPU-bound submission, the Vulkan revisit trigger fires. If they
show fill-rate bound, the answer is resolution scaling — not a new API.
