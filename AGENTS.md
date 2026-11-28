# AGENTS.md

Repository guide for anyone, human or automated, changing this codebase.

## Before you start

1. Read [docs/00-feasibility.md](docs/00-feasibility.md). It defines what can be
   built without a Unity licence and what is blocked. Proposing a feature that
   depends on a blocked gate wastes everyone's time.
2. Read [docs/01-architecture.md](docs/01-architecture.md) for the layer
   boundaries and the lifecycle contract.
3. Check [docs/05-testing.md](docs/05-testing.md) to see which checks you can run
   locally and which are device- or CI-gated.

## Commands

| Task | Command |
| --- | --- |
| Build the C++ core, run 32 tests, build the PoC | `bash scripts/build-native.sh` |
| Run the PoC for a specific backend | `./build/native/unitydroid-poc --vulkan --gles3 --size 1280x720` |
| Validate a Unity project | `cd automation && python3 -m unitydroid_automation scan <path> --records ../compat/records` |
| Run the validator suite | `cd automation && python3 -m pytest` |
| Lint the Python tooling | `cd automation && python3 -m ruff check .` |
| Managed self test | `dotnet run --project managed/tests/UnityDroid.Managed.SelfTest` |
| Android build | `gradle :app:assembleDebug` |
| Everything runnable here | `bash scripts/test-all.sh` |

There is no Gradle wrapper in the tree. Use Gradle 8.9 or newer, or open the
project in Android Studio. `scripts/test-all.sh` prints skipped checks by name.

## Repository map

| Change | Goes in |
| --- | --- |
| Lifecycle or state rules | `native/src/lifecycle.cpp` plus its tests, never in Kotlin |
| New graphics backend | `native/include/unitydroid/renderer.hpp` enum first, then the backend |
| New JNI call | `native/jni/unitydroid_jni.cpp`, `app/src/main/java/dev/unitydroid/runtime/NativeRuntime.kt`, `app/src/main/java/dev/unitydroid/runtime/RuntimeSession.kt`; bump `kBridgeApiVersion` if semantics change |
| New project check | `automation/unitydroid_automation/project.py`, a code in `docs/02-compatibility-model.md`, and a test |
| Compatibility claim | `compat/records/*.json` only, with an evidence path |
| Build or CI stage | `.github/workflows/ci.yml` and `docs/04-build-system.md` together |
| Developer tooling | `automation/` or `scripts/`, never inside the APK |

## Invariants

Break one of these and the pull request is wrong, whatever the tests say.

1. **No Unity artefacts.** No player, editor, managed assembly, `.apk`, `.aab`,
   `.unitypackage` or extracted game data may be committed. CI enforces this.
2. **Import copies bytes.** `.meta` files, line endings and encodings are
   preserved exactly. A normalised file is a corrupt file.
3. **A `.meta` file is only written with its existing GUID**, and only after the
   project index confirms the GUID is unique.
4. **`native/src` and `native/include` use the standard library only.** Android
   headers belong in `native/jni` or in a backend implementation.
5. **Compatibility claims need evidence.** The loader downgrades unsupported
   claims; do not work around it.
6. **Never convert a skipped device test into a passing host test.** Reporting a
   false pass is worse than reporting a gap.
7. **Keep the evidence rules.** If you cannot test it, say
   "unverified" in the documentation and the record.

## Code style

| Language | Rules |
| --- | --- |
| C++ | C++17, no exceptions required, no global state, no locks in `RuntimeSession`. Comments explain *why*. Public headers stay small and documented. |
| Kotlin | Forwards platform callbacks; owns no lifecycle rules. Handle safety lives in `RuntimeSession`. Prefer AndroidX over new dependencies. |
| Python | `from __future__ import annotations`, dataclasses, deterministic output (sorted iteration, no timestamps), line length 100, Ruff clean. |
| C# | Nullable enabled, warnings are errors, no NuGet dependency in the model. |
| Shell | `bash` with `set -euo pipefail`; print skips explicitly. |

Tests exercise real code paths and real files. Do not mock the module under
test. A fixture that is "broken on purpose" must say so in a comment or in its
documentation.

## Documentation

- Use the defined vocabulary from [docs/README.md](docs/README.md): implemented,
  unverified, not attempted.
- Update the test counts wherever they appear when you add or remove tests.
- Record architectural decisions as ADRs in `docs/adr/`; do not rewrite an old
  ADR, supersede it.
- A behaviour change without a documentation change is an incomplete change.

## Pull requests

- One concern per pull request; keep refactors separate from behaviour changes.
- State which checks you ran and which you skipped, with the reason.
- If you ran a device test, name the device, the Android build and whether it
  was a cold or warm start.
- New dependency: add a row to [THIRD_PARTY.md](THIRD_PARTY.md) with its licence.
- Commit messages: imperative subject, body explains *why* rather than restating
  the diff. Add `Co-authored-by: openhands <openhands@all-hands.dev>` when the
  work was produced with an agent.
