# UnityDroid

A Unity development environment for Android ARM64: runtime container, editor,
project management and build tooling, designed for phones and tablets rather
than as a desktop interface scaled down to fit.

> **Discontinued. This repository no longer receives updates.** Development has
> stopped because the project is not viable in its current form. No frame was
> ever presented on a physical device, the editor path depends on Unity
> components and licences that cannot be redistributed or bypassed, and the
> on-device build pipeline was never demonstrated. The code, the tests and the
> compatibility records remain published as a record of what was verified and
> what was not, so anyone continuing this work starts from evidence rather than
> from claims. The gates that were never met are listed in
> [docs/roadmap.md](docs/roadmap.md).

> **Last recorded state: milestone M0 (foundation).** The runtime container,
> project validator and compatibility model are implemented and tested. Editing
> scenes, executing Unity content and building APKs were **not** implemented.
> What is proven, and what is blocked on Unity licensing, is recorded in
> [docs/00-feasibility.md](docs/00-feasibility.md).

## At a glance

| | |
| --- | --- |
| Target | Android 8.0+ (API 26), `arm64-v8a` only |
| Toolchain | Kotlin 2.0 / AGP 8.7, C++17, Python 3.11+, .NET 8 |
| Runtime core | Portable C++17 with no Android headers; NDK only for the JNI target |
| Editor model | C# (`managed/`) plus Android UI |
| Licence | Apache-2.0 for this repository's code; Unity components are not included |

## What exists today

| Capability | State | Evidence |
| --- | --- | --- |
| Lifecycle state machine, backend selection, frame accounting, overlay renderer | Implemented | 32 host tests, `native/tests/` |
| Host proof-of-concept driver over the full Android callback sequence | Implemented | `build/native/unitydroid-poc` |
| JNI bridge with opaque handles and null safety | Implemented, unverified on device | `native/jni/unitydroid_jni.cpp` |
| Kotlin app: surface lifecycle, input, SAF project import, capability probe | Implemented, unverified on device | `app/`, instrumented test |
| Unity project validator: GUID integrity, orphan metadata, scene reference checks | Implemented | 88 Python tests, `automation/tests/` |
| On-device project summary after import: version, counts, integrity issues | Implemented (logic), unverified on device | `ProjectSummary.kt`, `ProjectSummaryTest` |
| Bounded import: budget reserved before each write, collision and truncation detection | Implemented, JVM-tested | `TreeImporter.kt`, `TreeImporterTest` |
| OpenGL ES 3 renderer: EGL context, shader program, triangle, device-loss recovery, render thread | Implemented, unverified on device | `native/src/gles_device.cpp`, `native/src/render_loop.cpp`, `native/src/render_host.cpp` |
| Debian ARM64 + Box64 editor experiment | Not attempted | `experiments/debian-box64/` |
| Unity text scene/prefab reader: object table, components, Transform hierarchy, external and prefab references | Implemented | `automation/unitydroid_automation/scene.py` |
| Player artifact inspection: ELF ABI, `SONAME`, `DT_NEEDED`, APK ABI and player libraries | Implemented | `automation/unitydroid_automation/artifacts.py` |
| Compatibility records with enforced evidence rules | Implemented | `compat/records/` |
| Managed model: Unity version, `.meta`, project index | Implemented, unverified | `managed/`, dependency-free self test |
| Scene/prefab editing, player integration, on-device build | Not attempted | [Roadmap](docs/roadmap.md) |

"Implemented, unverified" means the code exists but has not run on the target
because this environment has no JDK, Android SDK, NDK, .NET SDK or device. The
CI workflow covers those builds; the device lab covers behaviour.

## How it fits together

```mermaid
flowchart TB
    subgraph App["Android app (Kotlin)"]
        Activity["UnityDroidActivity"]
        Surface["RuntimeSurfaceView"]
        Store["WorkspaceStore (SAF import)"]
        Bridge["RuntimeSession / NativeRuntime"]
    end
    subgraph Core["Runtime core (C++17)"]
        Lifecycle["LifecycleMachine"]
        Backend["Backend selection"]
        Overlay["OverlaySurface"]
        Report["Session report (JSON)"]
    end
    subgraph Tools["Repository tooling"]
        Validator["Python validator + compat records"]
        Managed["C# project index"]
    end
    Activity --> Bridge
    Surface --> Bridge
    Bridge --> Lifecycle
    Lifecycle --> Backend
    Lifecycle --> Overlay
    Lifecycle --> Report
    Store --> Validator
    Validator -.->|"GUID and reference checks"| Managed
```

The same C++ core builds on a desktop, which is why lifecycle and overlay
behaviour can be verified without a device. Details, including the full
lifecycle contract, are in [docs/01-architecture.md](docs/01-architecture.md).

## Quick start

Prerequisites for everything below: a C++17 compiler and Python 3.11+. The
Android section additionally needs JDK 17, Android SDK 35 and NDK 27.

```bash
# 1. Native core: build, run the 69 tests, drive the proof of concept
bash scripts/build-native.sh
./build/native/unitydroid-poc --vulkan --gles3 --size 1280x720 --json /tmp/report.json

# 2. Validate a Unity project and read the compatibility report
cd automation
python3 -m pytest
python3 -m unitydroid_automation scan ../automation/fixtures/sample_project \
    --records ../compat/records --markdown /tmp/report.md

# 3. Every check this machine can run; skips are printed, never hidden
bash scripts/test-all.sh

# 4. Android build
gradle :app:assembleDebug
```

The proof-of-concept driver writes a JSON session report and an optional PPM
image of the overlay. A rejected lifecycle transition makes it exit non-zero.

Expected shape of the output (values vary by options):

```text
unitydroid-poc 0.1.0: backend=vulkan states=11 frames=28 inactive_ticks=4
unity 2022.3.62f3: 4 errors, 2 warnings; project_open=partial runtime=unverified editor=not_attempted build=not_attempted
```

The fixture project is intentionally broken: it seeds a missing `.meta`, an
orphan `.meta`, duplicate and malformed GUIDs and an unresolved reference, so
the validator has something to fail on. Exit code `1` is the expected result.

## Repository layout

```text
app/                       Kotlin application (Gradle module, ARM64 only)
native/
  include/unitydroid/      Portable interfaces: lifecycle, renderer, overlay, session
  src/                     C++17 implementation, standard library only
  jni/                     JNI entry points, compiled only for Android
  poc/                     Host driver for the runtime contract
  tests/                   Host unit tests (32)
  CMakeLists.txt           Android library and host builds
managed/                   C# editor model and dependency-free self test
automation/                Python validator, assessment, reports, CLI, fixtures
compat/                    Per-Unity-line records and JSON schema
docs/                      Architecture, feasibility, compatibility, ADRs, glossary
scripts/                   build-native.sh, test-all.sh
```

## Design rules

1. **No Unity binaries.** No player, editor, managed assemblies or packaged
   builds are committed. A CI job fails if one appears.
2. **Metadata is never rewritten on import.** Projects are copied byte for byte;
   defects are reported, not silently repaired.
3. **Claims are per level and need evidence.** Opening, running, editing and
   building are separate claims, recorded in `compat/records/` with a test path.
4. **The core builds without Android.** Code that cannot be tested on a host
   needs a documented reason and a device test.
5. **Skipped checks are printed.** `scripts/test-all.sh` names what it could not
   run instead of reporting a false pass.

## Documentation

| Start with | Why |
| --- | --- |
| [docs/README.md](docs/README.md) | Index, reading paths and documentation conventions |
| [docs/00-feasibility.md](docs/00-feasibility.md) | What is possible, what needs authorisation, what is verified |
| [docs/01-architecture.md](docs/01-architecture.md) | Layers, lifecycle contract, threading, storage |
| [docs/02-compatibility-model.md](docs/02-compatibility-model.md) | Metadata invariants, scanner codes, version policy |
| [docs/roadmap.md](docs/roadmap.md) | Milestones and their exit criteria |
| [AGENTS.md](AGENTS.md) | Build commands and repository conventions for contributors |

## Scope

In scope: opening and organising Unity projects on Android, validating their
metadata, editing where the format allows, and running content through a
licensed player path when one is available.

Explicitly out of scope: a new game engine, redistribution of Unity software,
desktop emulation, and 32-bit or x86 targets for the first milestone.

## Licence

This repository's code is licensed under Apache-2.0. Unity and Unity's
components remain subject to Unity's terms; nothing here grants rights to them.
No Unity code or binary is included. See [THIRD_PARTY.md](THIRD_PARTY.md) and
[docs/00-feasibility.md](docs/00-feasibility.md#decision-gates).
