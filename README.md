# UnityDroid

A Unity development environment for Android ARM64: a runtime container, an
editor, project management and build tooling, designed for phones and tablets
rather than as a desktop interface squeezed onto a small screen.

**Status: foundation (milestone M0).** The repository contains a working,
tested native runtime core, a real Android app shell, a Unity project validator
with compatibility records, and the feasibility study that decides what comes
next. It does not yet run Unity projects. See [docs/00-feasibility.md](docs/00-feasibility.md)
for what is verified and what is blocked on Unity licensing.

## What exists today

| Area | State | Evidence |
| --- | --- | --- |
| Lifecycle state machine, backend selection, frame accounting, overlay renderer | Implemented and tested on the host | 32 C++ tests, `scripts/build-native.sh` |
| Host proof-of-concept driver walking the full Android callback sequence | Implemented | `build/native/unitydroid-poc` |
| Kotlin app: surface, lifecycle forwarding, input, SAF project import, capability probe | Implemented, unverified on device | `app/`, instrumented test in `app/src/androidTest` |
| JNI bridge with opaque handles and null safety | Implemented, unverified on device | `native/jni/unitydroid_jni.cpp` |
| Unity project validator: missing/duplicate/invalid GUIDs, orphan metadata, reference scan | Implemented and tested | 42 Python tests |
| Compatibility records with evidence rules | Implemented | `compat/records/`, `compat/README.md` |
| Managed editor model: version, `.meta`, project index | Implemented, unverified (no .NET here) | `managed/`, self test |
| Scene/prefab editing, player integration, on-device build | Not attempted | [docs/roadmap.md](docs/roadmap.md) |

## Quick start

```bash
# 1. Native core: build, run tests, drive the proof of concept
bash scripts/build-native.sh
./build/native/unitydroid-poc --vulkan --gles3 --size 1280x720 --json /tmp/report.json

# 2. Validate a Unity project and read the compatibility report
cd automation
python3 -m pytest
python3 -m unitydroid_automation scan ../automation/fixtures/sample_project \
    --records ../compat/records --markdown /tmp/report.md

# 3. Everything this machine can run (skips are printed, not hidden)
bash scripts/test-all.sh

# 4. Android build (needs JDK 17, Android SDK 35, NDK 27)
gradle :app:assembleDebug
```

The proof-of-concept driver prints a JSON session report: selected backend,
surface size, frame counts, inactive ticks, overlay checksum and the full
transition log. A rejected transition makes it exit non-zero.

## Repository layout

```
app/                 Kotlin Android application (Gradle module)
native/
  include/unitydroid Portable interfaces (lifecycle, renderer, overlay, session)
  src/               C++17 implementation, no Android headers
  jni/               JNI entry points, compiled only for Android
  poc/               Host driver for the runtime contract
  tests/             Host unit tests (32)
  CMakeLists.txt     Android (.so) and host (poc + tests) builds
managed/             C# editor model and its dependency-free self test
automation/          Python validator, compatibility assessment, reports, CLI
compat/              Per-Unity-line records and their JSON schema
docs/                Architecture, feasibility, compatibility, build, testing, ADRs
scripts/             build-native.sh, test-all.sh
```

## Design rules

- **No Unity binaries in this repository.** No player, no editor, no managed
  assemblies, no packaged builds. CI enforces it.
- **`.meta` files are never rewritten during import.** Import is a byte-for-byte
  copy; broken metadata is reported, not silently repaired.
- **Compatibility is claimed per level and only with evidence.** Opening,
  running, editing and building are separate claims in `compat/records/`.
- **The core builds without Android.** If a change cannot be tested on a host,
  it needs a documented reason and a device test.
- **Skipped checks are printed.** `scripts/test-all.sh` names what it could not
  run.

## Documentation

Start at [docs/README.md](docs/README.md). The two documents worth reading first
are [docs/00-feasibility.md](docs/00-feasibility.md) and
[docs/01-architecture.md](docs/01-architecture.md).

## Not part of this project

- A new game engine, or a replacement for Unity.
- Redistribution of Unity's player or editor binaries.
- Emulation of a desktop environment on the phone.
- x86 or 32-bit ARM targets: the first milestone is `arm64-v8a` only.

## Licence

Apache-2.0 for this repository's own code. Unity and Unity's components remain
subject to Unity's terms; nothing here grants rights to them. See
[THIRD_PARTY.md](THIRD_PARTY.md).
