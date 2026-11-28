# AGENTS.md

Instructions for anyone (human or agent) working in this repository.

## What this project is

A Unity development environment for Android ARM64. Read
`docs/00-feasibility.md` before proposing features: it defines what is possible
without a Unity licence and what is blocked.

## Commands

```bash
bash scripts/build-native.sh          # C++ core, 32 tests, PoC driver
bash scripts/test-all.sh              # everything runnable here; prints skips
cd automation && python3 -m pytest    # validator suite (42 tests)
python3 -m unitydroid_automation scan <project> --records compat/records
gradle :app:assembleDebug             # Android build, needs SDK 35 + NDK 27
dotnet run --project managed/tests/UnityDroid.Managed.SelfTest
```

There is no Gradle wrapper in the tree; use a locally installed Gradle 8.9+ or
open the project in Android Studio.

## Layout rules

| Change | Where it goes |
| --- | --- |
| Lifecycle/state logic | `native/src/lifecycle.cpp` + tests, never in Kotlin |
| New graphics backend | `native/include/unitydroid/renderer.hpp` enum first, then backend |
| New JNI call | `native/jni/unitydroid_jni.cpp` + `NativeRuntime.kt` + `RuntimeSession.kt`; bump `kBridgeApiVersion` if semantics change |
| New project check | `automation/unitydroid_automation/project.py` + a code in `docs/02-compatibility-model.md` + test |
| New compatibility claim | `compat/records/*.json`, only with an evidence path |
| Host-only tooling | `automation/` or `scripts/`, never in the APK |

## Invariants that must not be broken

1. No Unity binary, assembly, player, `.apk`, `.aab` or extracted game data is
   committed. CI fails if one appears.
2. Import copies bytes. Do not "normalise" `.meta` files or line endings.
3. A `.meta` file may only be written with its existing GUID preserved, and only
   after the index confirms the GUID is unique.
4. `native/src` and `native/include` may only include the C++ standard library.
   Android headers belong in `native/jni` or in a backend implementation.
5. Every compatibility status needs evidence; the loader downgrades claims
   without it. Do not bypass that.
6. A skipped test is printed as skipped. Never convert a skipped device test into
   a passing host test.

## Style

- C++17, no exceptions required for the core, no global state, no locks in
  `RuntimeSession`. Comments explain *why*, not *what*.
- Kotlin: forwards platform callbacks, owns no lifecycle rules. Nullable handle
  safety is enforced in `RuntimeSession`.
- Python: `from __future__ import annotations`, dataclasses, deterministic output
  (sorted iteration, no timestamps in reports).
- C#: nullable enabled, warnings are errors, no NuGet dependencies in the model.
- Tests use real files and real code paths. No mocks of the modules under test.

## Documentation rules

Use the three defined words consistently: implemented, unverified, not
attempted. If a document says "supports", there must be an evidence path. Update
`compat/records/` and `docs/roadmap.md` when a milestone closes.

## Pull requests

- One concern per PR.
- State which checks were run and which were skipped, with the reason.
- If a device test was run, name the device and Android build.
- If a dependency is added, add a line to `THIRD_PARTY.md`.
