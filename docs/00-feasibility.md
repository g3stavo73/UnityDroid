# Feasibility and dependency assessment

This document is the gate for the rest of the project. It answers three
questions honestly:

1. What can be built without Unity's permission?
2. What requires an agreement with Unity before anything ships?
3. What has actually been demonstrated in this repository, and what has not?

## Status at this commit

Verified by tests that run on a normal Linux machine:

| Capability | Evidence |
| --- | --- |
| Portable lifecycle state machine (9 events, 8 states, rejected transitions recorded) | `native/tests/test_lifecycle.cpp`, 8 tests |
| Graphics backend selection policy with Vulkan/GLES3/None and forced overrides | `native/tests/test_renderer.cpp`, 5 tests |
| Deterministic editor overlay (grid, safe area, selection, checksum, PPM output) | `native/tests/test_overlay.cpp`, 12 tests |
| Session behaviour: Android callback order, pause accounting, input, JSON report | `native/tests/test_session.cpp`, 7 tests |
| Host proof-of-concept driver walking the full lifecycle | `native/poc/main.cpp`, run in CI |
| Unity project structural validation, GUID integrity, reference scanning | `automation/tests/test_project.py`, 14 tests |
| Unity version parsing and ordering for alpha/beta/final/patch streams | `automation/tests/test_unity_version.py`, 12 tests |
| Evidence-based compatibility records with downgrade rules | `automation/tests/test_compat.py`, 9 tests |
| Markdown and JSON reporting, CLI exit codes | `automation/tests/test_report_and_cli.py`, 7 tests |

Not verified here, because the toolchain is absent from this environment:

| Capability | Blocker |
| --- | --- |
| Kotlin/Gradle build, APK packaging | No JDK, Android SDK or Gradle in this container; CI workflow defines the build |
| JNI symbol resolution on a device | Requires `libunitydroid.so` built by the NDK and an ARM64 device or emulator |
| C# managed model | No .NET SDK in this container; CI runs `dotnet run` on the self test |
| Vulkan or EGL surface creation | No implementation yet, by design (see roadmap M2) |
| Any Unity runtime execution | Nothing to execute yet; see the licensing gate below |

The rule for this repository: a level in `compat/` may only say `verified` when
a test in the tree names it as evidence. The loader enforces this and downgrades
claims without evidence.

## What Android already provides

This matters because it removes roughly half of the work that a Linux port
faces. The NDK exposes, as platform services:

- bionic libc and a supported C++ runtime (`libc++_static`/`libc++_shared`)
- JNI and the Java/Kotlin runtime
- `AAssetManager` for APK-internal assets
- `ANativeWindow`, EGL, and the Vulkan loader
- `ALooper`, input queues, `AChoreographer`
- OpenSL ES and AAudio, plus `AMediaCodec`/`AMediaExtractor`
- `android/log.h`

A Linux-based port has to reimplement most of that list. The reference project
`portmaster-unity` indeed ships adapters for `AAssetManager`, `ANativeWindow`,
EGL glue, `ALooper` input, OpenSL ES and a logging shim (see
`docs/03-reference-portmaster-unity.md`). Those files are evidence of how Unity's
player uses those interfaces, and they are also a checklist of what must be
tested on Android — but they are not code to port.

## What Unity controls

Unity's editor and player are proprietary. Four consequences shape every
milestone:

1. **No Unity binary may enter this repository.** That includes players,
   `libunity.so`, `libil2cpp.so`, reference assemblies and the editor's managed
   assemblies. `.gitignore` covers player output directories and CI checks the
   tree for obvious violations.
2. **Project compatibility is not runtime compatibility.** Reading `Assets/` and
   `.meta` files is file-format work. Executing content requires a player, and
   the player is licensed, not redistributable.
3. **Editor parity requires authorization.** Loading, serializing and modifying
   scenes and prefabs depends on formats and, for some features, on Unity code.
   The project cannot promise feature parity with the desktop editor before that
   is demonstrated under a licence that permits it.
4. **Builds are entangled with licensed tooling.** Gradle and the Android
   toolchain are open, but IL2CPP, Bee and the player build pipeline are Unity's.
   A build produced on the device would still be a Unity-licensed artifact.

Design response: UnityDroid builds its own integration layer and works with
artifacts the user produces under their own Unity licence. Nothing in this
repository redistributes Unity code, and the compatibility records describe what
*our* code does, not what Unity's code should do.

### Decision gates

| Gate | Question | Blocks | Owner |
| --- | --- | --- | --- |
| G1 | Which Unity components may be redistributed, if any, under a licence we can rely on? | Shipping a runtime; bundling a player | Project lead + legal review |
| G2 | May a user-supplied player be invoked/instrumented by our loader, and under which terms? | Milestone 3 runtime work | Project lead + legal review |
| G3 | Which scene/prefab serialization features can be implemented from the file format alone? | Editor depth per Unity line | Engineering |
| G4 | Is on-device IL2CPP/Gradle packaging feasible in memory and time on 8 GB ARM64? | Local build promise | Engineering, measured |

Until G1 and G2 are answered, the project can legitimately deliver: project
management, file and asset organisation, validation, editing of text-based
assets, scene *structure* editing where the format is understood, and the
runtime container (lifecycle, surface, input, audio routing) that a licensed
player would plug into.

## Risk register

| Risk | Likelihood | Impact | Mitigation in this tree |
| --- | --- | --- | --- |
| Unity licence forbids the intended runtime use | High | Blocks the runtime milestone | Gates G1/G2; no Unity code in tree; runtime interface kept behind `GraphicsBackend`/session boundary |
| Serialized formats drift between Unity versions | Certain | Editor breaks silently on new lines | Version-scoped compatibility records; per-line tests; report refuses to claim unknown lines |
| GUID/meta corruption during import | Medium | Broken references, silent data loss | Byte-for-byte import; validator treats meta integrity as an error; tests seeded with every corruption mode |
| Device thermal throttling misread as a runtime bug | Medium | Wrong conclusions from benchmarks | Frame stats record timestamps; benchmarking guidance requires sustained runs with thermals logged |
| Vulkan present but unusable on a driver | High on some SoCs | Crash on start | Auto policy can be forced to GLES3; failure path records the backend and reason |
| On-device build is impossible | Medium | Product promise must change | Build stages documented separately; remote build treated as an option, not a hidden dependency |
| Scope collapse into "looks like the Unity editor" | Medium | No verifiable value | Every claim needs a test; overlay checksum and compatibility records make progress measurable |

## What the first milestone proves

The proof of concept proves the container, not Unity execution:

- Kotlin owns the Android lifecycle and forwards it to C++ through JNI.
- C++ owns the state machine and refuses illegal transitions instead of
  assuming callbacks arrive in order.
- The same C++ compiles on the host, where 32 tests and a driver exercise the
  full sequence including pause/resume, resize, surface loss and stop.
- Graphics capability detection is real (PackageManager + GLES version) and the
  selection policy is deterministic.
- The editor overlay is rendered deterministically and has a checksum that can be
  compared across runs and devices.

What it does not prove: that a Unity project runs. That requires G1/G2 first.

## Definition of done for "runs on Android"

A milestone may only claim runtime support when, on a physical ARM64 device:

1. The APK starts, creates a surface and survives background/foreground and
   rotation without losing session state.
2. A trace of lifecycle events matches the documented contract, with no rejected
   transitions.
3. Sustained 10-minute frame timing is recorded with thermals and battery level.
4. `compat/records/<line>.json` names the test that produced the evidence.
