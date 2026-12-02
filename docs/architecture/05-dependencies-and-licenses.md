# Dependencies & Licences

The brief requires a ₹0 budget, no game engines, and that every dependency and
asset be recorded with its licence.

**Rule:** a dependency that is not listed here does not exist in the build. CI
checks this file's presence; reviewers check the diff.

---

## 1. Current dependencies

### Build & test (not shipped in the APK)

| Tool | Version | Licence | Used for | Commercial use |
|---|---|---|---|---|
| CMake | 3.20+ | BSD-3-Clause | build system | yes |
| Ninja | 1.11+ | Apache-2.0 | build backend | yes |
| Clang / NDK toolchain | NDK 27+ | Apache-2.0 w/ LLVM exceptions | compiling | yes |
| Android SDK build-tools | 34+ | Apache-2.0 | aapt2, zipalign, apksigner | yes |
| GCC (host only) | 12 | GPL-3.0 w/ runtime exception | host tests | yes (runtime exception) |

### Runtime libraries shipped in the APK

| Library | Licence | Why | Alternative considered |
|---|---|---|---|
| **None yet** | — | Phase 0 is pure C++ standard library | — |

This is deliberate. Container, serialisation, CRC and test harness are all
hand-written (~700 lines total) precisely because every added runtime
dependency is a licence obligation and a supply-chain risk on a ₹0 budget.

---

## 2. Candidates under evaluation (not yet adopted)

Listed for transparency; **none of these are in the build**.

| Candidate | Licence | Purpose | Concern |
|---|---|---|---|
| stb_image | MIT / public domain | PNG/JPG decode | fine; header-only |
| miniaudio | MIT / public domain | audio device + decode | single header, no deps |
| stb_vorbis | MIT | OGG decode | fine |
| Vulkan-Hpp | Apache-2.0 | Vulkan bindings | deferred with Vulkan |
| Zstd | BSD-3 | save compression | unneeded until saves are large |
| Jolt Physics | MIT | rigid body | heavy; only if vehicles need it |

Anything adopted must be: permissively licensed, commercially usable, vendored
with its `LICENSE` file copied into `third_party/<name>/LICENSE`, and recorded
in the table above with the exact commit or version.

---

## 3. Explicitly forbidden

Per the brief, these are never to be introduced:

- Godot, Unity, Unreal Engine
- libGDX, jMonkeyEngine, Cocos2d-x, Defold, Bevy, O3DE
- Any dependency that is a game engine, or that bundles one
- GPL/AGPL runtime libraries shipped in the APK (obligations incompatible with
  a closed store build)
- Assets without a recorded commercial-use-friendly licence

---

## 4. Android platform APIs

Used via NDK, no licence obligation:

| API | Purpose |
|---|---|
| `android_native_app_glue` | NativeActivity glue (Apache-2.0, vendored from NDK) |
| EGL / GLES 3.x | rendering |
| `AAssetManager` | reading APK assets |
| `AAudio` / OpenSL ES later | audio output |
| `AConfiguration`, `AInputQueue` | device config and input |

---

## 5. Asset licensing register

**No art or audio assets have been created or downloaded yet.** When the first
ones land, every entry must record: filename, source URL, author, licence,
licence file path, and whether commercial use is permitted.

The register will live at `assets/LICENSE_REGISTER.csv` and will be checked by
CI for: every asset file has exactly one row.

Current state: **empty, and that is accurate** — inventing a licence table for
assets that do not exist would be fabrication.
