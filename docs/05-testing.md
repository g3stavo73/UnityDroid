# Testing strategy

## What runs where

| Layer | Command | Environment | Gate |
| --- | --- | --- | --- |
| Native core + overlay + session | `bash scripts/build-native.sh` | Any C++17 compiler | CI, pre-commit |
| Host proof of concept | `build/native/unitydroid-poc --vulkan --gles3` | Same | CI |
| Project validator and compat reports | `cd automation && python3 -m pytest` | Python 3.11+ | CI |
| Managed model | `dotnet run --project managed/tests/UnityDroid.Managed.SelfTest` | .NET 8 | CI |
| Kotlin/Gradle build | `gradle :app:assembleDebug` | JDK 17 + Android SDK 35 + NDK 27 | CI |
| JNI contract, surface, lifecycle on device | `gradle :app:connectedDebugAndroidTest` | ARM64 device or emulator | Device lab |
| Editor overlay on device | instrumented test comparing two identical runs' `overlay.checksum` | Device | Device lab |

`bash scripts/test-all.sh` runs everything that this machine can run and prints a
skip line for the rest. It is intentionally loud about skips: a silent skip is
how a project convinces itself it is tested.

## What the host tests actually cover

`native/tests/` (32 tests) exercise the compiled C++ core, not a model of it:

- every legal and illegal lifecycle transition, including duplicate Android
  callbacks and surface loss
- backend selection for Vulkan/GLES3/None and forced preferences
- overlay projection corners, grid line counts, clipping, determinism, PPM
  encoding
- session behaviour: frame counting, inactive ticks, input recording, JSON
  report contents, invalid configuration rejection, byte-for-byte determinism
  across two identical runs

`automation/tests/` (42 tests) run against real directories on disk:

- a sample Unity project with every seeded metadata defect
- a freshly generated clean project
- malformed versions, malformed records, missing directories, ignored names
- report rendering and CLI exit codes

## Determinism as a test tool

The overlay renderer has no GPU dependency, so its output is reproducible. Tests
compare a checksum instead of shipping screenshots:

- the same lifecycle and input produce the same checksum on every machine
- input changes the image; a different surface size changes it; clearing does not
- the checksum is included in the session JSON report, so an instrumented device
  test can assert that two identical runs agree on the device too. A fixed
  golden value is deliberately not used across ABIs: pixel rounding may differ
  between x86 and ARM64, and a flaky device test is worse than none

This catches overlay regressions without a screenshot service and without
pretending that a CPU-rendered overlay is the game renderer.

## Device testing rules

1. Tests that require a device must never be reported as passing on a host.
2. Every runtime claim in `compat/records/` must name the test and the device.
3. Sustained runs, not short bursts: thermal throttling invalidates a 30-second
   benchmark. Record battery level, ambient conditions if known, and frame times
   over at least 10 minutes.
4. A rejected lifecycle transition during a device test is a failure even if the
   app looks fine, because it means the contract in `docs/01-architecture.md` and
   the platform disagree.
5. Vulkan and OpenGL ES 3 are separate test runs. A device that advertises Vulkan
   but fails to create a context is a real result and gets recorded.

## CI shape

`.github/workflows/ci.yml` has five jobs:

- `native`: build and run the core tests and the proof-of-concept driver, then
  upload both backend reports
- `python`: lint, run the validator suite, and scan the fixture project
  (expected to fail with errors, which the job asserts)
- `managed`: `dotnet build` and the self test
- `android`: `gradle :app:assembleDebug`, uploading the APK artifact
- `repository-guard`: fail if a Unity binary, packaged build or generated
  directory is tracked

The Android job proves compilation, not behaviour. Behaviour needs the device
lab, and the device lab is not simulated by an emulator that shares the host's
GPU and memory characteristics.

## Gaps that are known and not hidden

- No test covers Unity serialization round-trips yet, because no serializer
  exists.
- No test covers audio, input latency, or frame pacing on real hardware.
- The 4 MB reference-scan limit is not exercised by a fixture; it is a defensive
  bound, and a test would need a large binary asset.
- Kotlin unit tests are not present because the Kotlin layer contains no logic
  worth testing in isolation: it forwards callbacks. When it grows logic (for
  example, gesture interpretation), it needs tests.
