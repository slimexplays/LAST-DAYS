# LAST DAYS — Agent Mode capability assessment

**Date:** 2026-12-01
**Branch:** `arena/d24143a7-last-days`
**Status:** every claim below was executed and observed in this workspace, not assumed.
Raw evidence is in the three probe workflows under `.github/workflows/` and in
[PR #1](https://github.com/slimexplays/LAST-DAYS/pull/1).

---

## Verdict

**Yes — with one hard architectural constraint.**

> The agent sandbox **cannot** compile Android. All Android compilation must happen
> in **GitHub Actions**, which I drive entirely through the `gh` CLI. That path is
> verified working end-to-end: I built and published a real, signed, native
> (no-Gradle, no-Java, no-engine) APK.

Source code, architecture, logic testing, documentation and repository work all
happen directly in the sandbox at normal speed. Only the *last mile* — turning C++
into an APK — is delegated to CI.

You never touch a terminal. You install APKs from a Releases link, and everything
else (source, ZIPs, reports) appears in your workspace viewer.

---

## 1. Does the sandbox support Android SDK and NDK?

**No. The sandbox itself has no Android SDK, no NDK, and no JDK.** Verified:

| Check | Result |
|---|---|
| `ANDROID_HOME` / `ANDROID_NDK_ROOT` | unset |
| `sdkmanager`, `adb`, `aapt2`, `apksigner` | MISSING |
| `java`, `javac` | MISSING |
| `cmake`, `ninja`, `clang` | MISSING |
| `apt-get update` | fails — `deb.debian.org` unreachable |
| `dl.google.com` (SDK/NDK downloads) | blocked (TLS killed after handshake) |
| `maven.google.com`, `repo.maven.apache.org`, `services.gradle.org` | blocked |

Network from the sandbox is an allowlist: **github.com, codeload.github.com,
api.github.com, pypi.org, registry.npmjs.org** only. Everything Google, Maven,
Gradle or Debian-hosted is unreachable.

What the sandbox *does* have: Debian 12, **2 vCPU / 3.8 GB RAM / 20 GB free**,
`g++ 12` with full C++20, Python 3, Node, git, `gh`, zip/unzip.

**Practical consequence:** there is no local NDK escape hatch. Even if I pulled a
1 GB toolchain from a random GitHub mirror, `aapt2`, `apksigner`, `android.jar`
and platform `build-tools` all still live on blocked Google hosts. Local APK
production is not viable, and I will not pretend otherwise.

---

## 2. Can I compile an Android APK in this workspace?

**Not in the sandbox — but yes, through GitHub Actions, and it is verified.**

I proved this rather than asserting it. `.github/workflows/apk-build-probe.yml`
builds a **real signed APK from pure C++** and publishes it as a Release asset.
Observed results:

```
release tag        probe-3
asset              last-days-probe.apk
size               49,586 bytes
sha256             59f25b1e1ca19d69f53ef4236807dda8049078d2fa58cebc09389d903bca6c48
minSdkVersion      26
targetSdkVersion   34
package            com.lastdays.probe
launchable-activity android.app.NativeActivity
```

Built with `clang --target=aarch64-linux-android26` → `aapt2 link` →
`zip` → `zipalign` → `apksigner sign` → `apksigner verify`. **No Gradle, no
`d8`/dex, no Java source, no game engine.**
`android_main()` is entered directly through `android_native_app_glue`, creates
an EGL context, and issues a GLES2 clear + swap.

The CI runner toolchain, read off the live runner:

```
build-tools   37.0.0
platforms     android-34 … android-37.2
NDK           27.3.13750724, 29.0.14206865, 30.0.16248370
JDK           25.0.5.1 LTS
cpus          4
```

A separate smoke test cross-compiled the same C++ to **arm64-v8a, armeabi-v7a
and x86_64** in one pass — so all three ABIs are confirmed buildable.

This is a genuinely good fit for your constraints: because the game is a custom
C++ framework with `NativeActivity`, we need **no Gradle and no Java at all**.
The build is a few clang + aapt2 commands, which is far simpler to drive from
CI than a typical Android project.

**Honest caveat about iteration speed:** each APK round-trip is a CI run, roughly
1–3 minutes of wall clock, plus my polling. That is fine for milestone builds but
not for tight edit-compile-loop development — which is exactly why the
architecture below keeps the engine host-buildable.

---

## 3. Can I create and maintain a GitHub repository?

**Yes, verified.** Token is a GitHub App installation token with `admin` on
`slimexplays/LAST-DAYS`.

| Operation | Verified |
|---|---|
| read repo metadata, issues, releases | yes |
| push commits to branch | yes |
| create branch, open PR | yes — opened draft PR #1 |
| create Release + upload assets | yes — `probe-3` |
| read check-run annotations | yes (this is how I read CI results) |
| Actions admin settings | no — 403 on an App token. Not needed. |

One real limitation I had to work around: **I cannot read Actions logs or
download Actions artifacts.** Those are served from
`*.blob.core.windows.net` and `results-receiver.actions.githubusercontent.com`,
both blocked. I confirmed the failure directly:

```
gh run download → EOF   (productionresultssa13.blob.core.windows.net)
gh run view --log → EOF (results-receiver.actions.githubusercontent.com)
```

I worked around it by having CI emit `::notice::` annotations, which *are*
readable through the API. From now on every workflow will report results that
way. This is a solved problem, but it shapes how CI is written: **CI must
self-report, it cannot rely on me reading its logs.**

---

## 4. Can I provide downloadable ZIP files?

**Yes for anything I generate in the sandbox — verified.**
`zip -r` works; ZIPs land in the workspace and I can open them in your viewer.

**No for CI-produced binaries.** Because I can't reach the artifact blob host, an
APK or engine binary built in CI cannot be handed to you from the sandbox. It goes
to **GitHub Releases** instead, which you download in a browser — that is verified
and is the correct home for binaries anyway.

So the delivery model is:

| Artifact | Where you get it |
|---|---|
| Source snapshots (`.zip` / `.tar.gz`) | workspace viewer |
| Design docs, capability reports, test output | workspace viewer |
| Signed APKs, perf captures | GitHub Releases |
| Commits, diffs, review | pull requests on `main` |

**One gotcha I verified:** the workspace only persists files outside the excluded
build directory names (`dist`, `build`, `out`, `node_modules`, …). Generated
archives must be written outside those directories or they vanish.
APKs never go in git — Releases is the channel.

---

## 5. Development stages

The plan is deliberately **host-first**: the engine must build and run as a
desktop binary in this sandbox before it ever touches Android. That is what makes
the toolchain restriction harmless — 90% of iteration is local, fast, and
verifiable.

**M0 — Foundations (CI only)**
Repo layout, CMake for host + NDK toolchain file, `build.yml`, artifact
versioning, coding standards. Exit: CI builds all 3 ABIs and produces a signed
APK containing a red clear-color screen.

**M1 — Platform layer**
`Window`, `Input`, `Clock`, `Assets`, `Log` behind a narrow interface, with two
backends: `HostSDL`/headless and `AndroidNativeActivity`. EGL/GLES context
creation, lifecycle (pause/resume/back, `destroyRequested`), 16 KB page-size
alignment configured and verified.
Exit: identical engine binary logic runs on host and device; device reports
context + frame timing.

**M2 — Renderer core**
GLES 3.x first (Vulkan later behind the same `Renderer` interface). Framebuffer,
mesh, shader and texture abstractions; culling, instancing, material batching;
ASTC texture pipeline (ETC2 fallback). **A host render harness that rasterizes
the same draw commands to PNG** so I can verify visuals in-sandbox without a GPU.
Exit: deterministic render of a scene graph to PNG, diffed against a reference.

**M3 — World + streaming**
Chunked world, heightmap/biome generation from a seeded PRNG, LOD, async
load/unload ring, physics-free collision heightfield, origin rebasing for
floating-point drift. Determinism test: same seed ⇒ identical chunk hash.
Exit: verified in-sandbox walk simulation across chunk boundaries with stable
memory ceiling.

**M4 — Camera + player**
First-person and third-person on one camera rig, spring arm, collision-aware
third-person boom, input mapping, mobile touch + gamepad.
Exit: camera math unit-tested; state transitions verified headlessly.

**M5 — Survival systems**
Health/hunger/thirst/warmth/fatigue, inventory, crafting, loot tables, time-of-day.
Exit: fully headless, unit-tested, deterministic.
*(Already prototyped in-sandbox: determinism, capacity limits and death-tick
progression all pass under plain `g++`.)*

**M6 — NPCs, shops, economy**
Entity AI (state machines + behavior trees), schedules, dialogue graphs, price and
supply/demand simulation, barter and currency sinks/faucets.
Exit: headless economy soak test — no runaway inflation, no debt deadlock.

**M7 — Weather + day cycle**
Volumetric-ish sky, time-of-day lighting, rain/snow/fog, wind affecting foliage
and sound, temperature coupling into survival.
Exit: atmospheric constants and gameplay coupling unit-tested.

**M8 — Zombies + combat**
Spawn directors, horde density budgets, hearing/sight perception, pathfinding
(navmesh or grid A*), hit detection, melee/firearms, stamina.
Exit: horde simulation soak test with a fixed step budget; pathfinding
benchmarked headlessly.

**M9 — Base building**
Grid-snapped structural pieces, sockets, structural integrity rules, destruction,
persistence, NPC raiding.
Exit: build/validate/destroy invariants fuzzed headlessly.

**M10 — Content, performance, release**
Asset packing, save format + migration, settings (render scale, draw distance),
perf HUD, memory budget enforcement for the 3 GB floor, Play Store packaging,
signing and release.

**Reality check on scope.** Your feature list — streamed open world, dual camera,
NPC/shop/economy, weather, zombies, deep base building — is a multi-year effort
for a small studio. What I can realistically produce is a **well-architected,
genuinely playable vertical slice** that is correct at the systems level and
verifiable at every stage, not a finished commercial open-world game. I would
rather say that now than imply otherwise.

---

## 6. Limitations testing a real Android game

This is the weakest part of the setup, and I want to be blunt about it.

**No device or emulator access from the sandbox.** Verified: no `adb`, no
`/dev/kvm`, no `/dev/dri`, no EGL/GLES/Vulkan libraries, no X server, no
`ffmpeg`. The sandbox is a CPU-only VM with no display and no Android runtime.

**Emulator in CI: attempted, not yet working.** GitHub's Ubuntu runner *does*
expose hardware virtualization — I measured `kvm=present` and `vmx`/`svm` CPU
flags on the runner. That was promising. But
`reactivecircus/android-emulator-runner` **failed to boot twice** — API 34
`google_apis` and API 34 `default`, with the boot timeout raised to 1500 s, on
`4 vCPU`. Both runs died with `Timeout waiting for emulator to boot.` I have
demoted that probe to manual-only so it stops burning CI minutes. I am not going
to claim emulator testing works when I watched it fail twice. It may be
achievable with more iteration (different API level, `-no-window` + swiftshader
tuning, a self-hosted runner), but it is **unproven.**

**What that means concretely — I cannot verify:**

- frame rate, frame pacing, or thermal throttling on real Mali/Adreno GPUs
- real GPU driver behaviour — GLES/Vulkan quirks, shader compiler differences
- actual memory pressure at 3 GB / 4 GB and the behaviour of the Android
  low-memory killer under streaming load
- storage streaming throughput, `AAssetManager` behaviour on real flash
- touch latency, gamepad mapping, on-device audio
- battery consumption
- **any on-device crash or freeze** — this needs your hands, or a working
  emulator we invest in later

SwiftShader software rendering on a CI VM would not be a meaningful proxy for
any of the GPU or performance items even if the emulator booted.

**What I can and verifiably do instead:**

- compile every ABI and fail the build on warnings
- unit-test all game logic headlessly and deterministically — *verified working
  in this sandbox with `g++`*
- render the same draw commands to PNG on the host and diff against references,
  so shading and culling bugs are caught without a GPU
- soak/benchmark simulation systems (AI, pathfinding, economy, horde counts) on
  the host with fixed-step budgets
- static analysis, sanitizer builds (ASan/UBSan) on the host
- validate APK structure, ABI contents and signatures in CI
- enforce a memory budget in code and fail CI when it is exceeded

**The honest split:** I can guarantee *it compiles, and its systems are correct*.
You have to confirm *it runs well on a real phone*. The sensible rhythm is: I
deliver a milestone APK to Releases, you install it and tell me what breaks, and
I fix it — with the goal of eventually getting a booting CI emulator so at least
crash-and-install failures are caught automatically.

---

## Requirements traceability

| Your requirement | Supported? | How it is verified |
|---|---|---|
| Native Android app | yes | signed APK built + published |
| Custom C++ framework | yes | pure C++, CMake, no engine |
| Android NDK | yes (CI) | NDK 27/29/30, 3 ABIs compiled |
| OpenGL ES / Vulkan | yes | GLES2 context + clear verified at build level; runtime unverified |
| No Godot/Unity/Unreal | yes | no engine dep exists |
| Massive streamed world | code yes, perf unverified | chunk determinism testable headlessly |
| FP + TP camera | yes | math unit-testable headlessly |
| NPCs/economy/survival/weather/zombies/building | logic yes, feel no | deterministic soak tests |
| 3 GB min / 4 GB rec. | designed, not measurable here | budget enforced in code; needs device |

---

## Recommendation

Proceed. The constraints are real but they do not block the project — they
reshape it:

1. **Engine stays host-buildable.** Every system has a headless path so it can be
   developed and tested at sandbox speed.
2. **CI is the Android compiler.** Small, well-self-reporting workflows.
3. **Releases are the binary channel.** You download APKs, never touch a CLI.
4. **You are the device test rig** until an emulator is proven to boot.

Nothing in the current repository touches `main`. PR #1 is a **draft** containing
only the three probe workflows as evidence — close it, or tell me to keep it as
the seed of the real `build.yml` and I will start on **M0**.
