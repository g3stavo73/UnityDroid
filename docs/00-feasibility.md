# Feasibility and dependency assessment

This document gates the rest of the project. It answers three questions:

1. What can be built without Unity's permission?
2. What requires an agreement with Unity before anything ships?
3. What has been demonstrated in this repository, and what has not?

Every later design document assumes the answers here. If a gate changes, the
assumptions in [02-compatibility-model.md](02-compatibility-model.md) and
[04-build-system.md](04-build-system.md) must be revisited.

## Summary

- **Buildable without a Unity licence:** project management, metadata
  validation, file and asset organisation, the runtime container (lifecycle,
  surface, input routing, backend selection) and text-asset editing where the
  format is understood.
- **Requires authorisation:** distributing or bundling any Unity player or
  editor component, and therefore any promise that Unity content executes.
- **Requires measurement:** on-device APK packaging. The Android SDK's build
  tools are the likely blocker, not memory or CPU alone.
- **Demonstrated in this repository:** the container and validator, on the host.
  Nothing that requires a device, the NDK or a Unity installation.

## Verification status

### Verified in this repository

| Capability | Evidence | Count |
| --- | --- | --- |
| Lifecycle state machine: 8 states, 9 events, rejected transitions recorded | `native/tests/test_lifecycle.cpp` | 8 tests |
| Backend selection: Vulkan, GLES3, none, forced overrides | `native/tests/test_renderer.cpp` | 5 tests |
| Deterministic overlay: projection, grid, clipping, checksum, PPM | `native/tests/test_overlay.cpp` | 12 tests |
| Session behaviour: callback order, pause accounting, input, JSON report | `native/tests/test_session.cpp` | 7 tests |
| Host driver over the full lifecycle | `build/native/unitydroid-poc`, run in CI | driver |
| Unity version parsing and ordering | `automation/tests/test_unity_version.py` | 12 tests |
| Project validation and GUID integrity | `automation/tests/test_project.py` | 14 tests |
| Evidence-based compatibility assessment | `automation/tests/test_compat.py` | 10 tests |
| Markdown/JSON reporting and CLI exit codes | `automation/tests/test_report_and_cli.py` | 7 tests |
| Shipped records load and their evidence paths exist | `automation/tests/test_repository_records.py` | 3 tests |

Reproduce with:

```bash
bash scripts/build-native.sh
cd automation && python3 -m pytest
```

### Not verified in this environment

| Capability | Blocker |
| --- | --- |
| Kotlin/Gradle build, APK packaging | No JDK, Android SDK, NDK or Gradle available here; `android` CI job defines the build |
| JNI symbol resolution and surface behaviour | Requires the NDK-built `libunitydroid.so` and an ARM64 device |
| C# managed model | No .NET SDK available here; `managed` CI job runs the self test |
| Vulkan or EGL context creation | No implementation by design; see milestone M2 in the roadmap |
| Any Unity content execution | Nothing to execute yet; see the gates below |

## What Android already provides

Roughly half of the work a Linux port faces is already solved by the platform.
The NDK exposes, as system services:

- bionic libc and a supported C++ runtime (`libc++_static` or `libc++_shared`)
- JNI and the Java/Kotlin runtime
- `AAssetManager` for APK-internal assets
- `ANativeWindow`, EGL and the Vulkan loader
- `ALooper`, input queues and `AChoreographer`
- OpenSL ES and AAudio, plus `AMediaCodec` / `AMediaExtractor`
- `android/log.h`

The reference project `portmaster-unity` reimplements several of these on glibc
Linux. That work is evidence of how a Unity player uses the interfaces, and it is
also a checklist for our device tests, but it is not code to port. See
[03-reference-portmaster-unity.md](03-reference-portmaster-unity.md).

## Constraints imposed by Unity

Unity's editor and player are proprietary. Four constraints follow, and every
milestone is shaped by them.

| ID | Constraint | Consequence |
| --- | --- | --- |
| C1 | No Unity binary may be redistributed by this project | Players, `libunity.so`, `libil2cpp.so`, reference assemblies and editor assemblies stay out of the repository; CI enforces it |
| C2 | Project compatibility is not runtime compatibility | Reading `Assets/` and `.meta` files is file-format work; executing content needs a licensed player |
| C3 | Editor parity needs authorisation | Loading, serialising and modifying scenes may depend on Unity code and on per-version formats |
| C4 | Builds are entangled with licensed tooling | Gradle and the Android toolchain are open; IL2CPP, Bee and the player build pipeline are Unity's |

The design response is consistent: UnityDroid owns the integration layer and
works with artefacts the user produces under their own Unity licence. Nothing in
this repository redistributes Unity code, and compatibility records describe
*our* code, not Unity's capabilities in the abstract.

## Decision gates

| Gate | Question | Blocks | Status |
| --- | --- | --- | --- |
| **G1** | Which Unity components may be redistributed, if any, under a licence we can rely on? | Shipping a runtime; bundling a player | Open — requires legal review |
| **G2** | May a user-supplied player be invoked or instrumented by our loader, and under which terms? | Runtime milestone (M3) | Open — requires legal review |
| **G3** | Which scene and prefab features can be implemented from the file format alone? | Editor depth per Unity line (M4) | Open — engineering investigation |
| **G4** | Is on-device IL2CPP and Gradle packaging feasible within 8 GB RAM and realistic time? | Local build promise (M5) | Open — requires measurement |

Gate status is binary: open or answered. An answered gate must be recorded in an
ADR with the evidence, not edited into this table alone.

## Risk register

| ID | Risk | Likelihood | Impact | Mitigation in this tree |
| --- | --- | --- | --- | --- |
| R1 | Unity licence forbids the intended runtime use | High | Blocks runtime milestone | Gates G1/G2; no Unity code in tree; runtime boundary kept behind the session and backend interfaces |
| R2 | Serialised formats drift between Unity lines | Certain | Editor breaks silently | Version-scoped records; per-line tests; unrecorded lines report `unknown` |
| R3 | GUID or metadata corruption during import | Medium | Broken references, silent data loss | Byte-for-byte import; integrity errors; fixtures seeded with every corruption mode |
| R4 | Thermal throttling misread as a runtime bug | Medium | Wrong benchmark conclusions | Frame timestamps in every report; device rules require sustained runs with thermals logged |
| R5 | Vulkan advertised but unusable on a driver | High on some SoCs | Crash or black frame on start | Auto policy with forced GLES3; failure path records backend and reason |
| R6 | On-device build proves impossible | Medium | Product promise must change | Build stages documented separately; remote build optional and off by default |
| R7 | Scope collapses into an editor look-alike | Medium | No verifiable value delivered | Claims require tests; overlay checksum and records make progress measurable |

## What the proof of concept proves

The PoC proves the container, not Unity execution:

- Kotlin owns the Android lifecycle and forwards it to C++ through JNI.
- C++ owns the state machine and rejects illegal transitions instead of assuming
  that callbacks arrive in a convenient order.
- The same C++ compiles on the host, where 32 tests and a driver exercise pause,
  resume, resize, surface loss and stop.
- Graphics capability detection uses real platform APIs, and backend selection is
  deterministic and recorded.
- The editor overlay renders deterministically and produces a checksum that can
  be compared across runs.

## What it does not prove

- That any Unity project runs, can be edited, or can be built. Those are gated by
  G1–G4 and by work not yet started.
- That the APK launches. The Kotlin and Gradle code has never been compiled in
  this environment.
- That the JNI contract holds on a device. The instrumented test exists but has
  not been executed.

## Definition of done for "runs on Android"

A milestone may claim runtime support only when, on a physical ARM64 device:

1. The APK starts, creates a surface, and survives background/foreground and
   rotation without losing session state.
2. The recorded lifecycle trace matches the contract in
   [01-architecture.md](01-architecture.md), with zero rejected transitions.
3. Sustained frame timing over ten minutes is recorded together with thermals and
   battery level.
4. `compat/records/<line>.json` names the test and the device that produced the
   evidence.
