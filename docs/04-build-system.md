# Build system: what a build actually requires

Building a Unity Android application is not "compile the C#". This document
lists the stages, what each one needs, and whether it can plausibly run on an
ARM64 phone. Nothing here is promised until it is measured on hardware; the
table is a research plan, not a feature list.

## Stage inventory

| Stage | Input | Tool | On-device feasibility | Notes |
| --- | --- | --- | --- | --- |
| 1. Project load | `Assets/`, `ProjectSettings/`, `Packages/` | our scanner + managed index | Implemented (host) | Read-only in this tree |
| 2. Script compilation (Mono) | `.cs` + assemblies | Roslyn / `csc` equivalent | Plausible | Managed code can be compiled with a managed compiler; the hard part is Unity's reference assemblies, which are licensed |
| 3. Script compilation (IL2CPP) | `.cs` | Unity's `il2cpp` + C++ generation | Unproven | Needs Unity's converter and a large intermediate tree; memory and time are the open questions |
| 4. Native compile | generated C++, plugin sources | NDK clang/LLVM (ARM64) | Plausible but heavy | NDK ships host-built LLVM binaries; an ARM64 NDK toolchain is not the standard distribution |
| 5. Asset processing | textures, shaders, audio | Unity's asset pipeline + platform codecs | Unproven | Requires Unity components; on Android, ETC2/ASTC hardware support helps validation but not conversion |
| 6. Gradle packaging | manifests, resources, native libs | JDK + Gradle + AGP + Android SDK build-tools | Improbable on device | AGP assumes a desktop JVM; an ARM64 JDK exists but AGP is not supported there, and the SDK build-tools are x86-64 binaries |
| 7. Signing | APK | `apksigner`/`jarsigner` | Plausible | Pure crypto; key management is the real concern |
| 8. Install | APK | `PackageInstaller` | Works | Session-based install, user confirmation required |

Stage 6 is the blocker for a fully local pipeline. That is an observation about
the Android SDK distribution, not a claim about what Unity can do.

## Two supported shapes, one boundary

```
Local (target)                     Remote (optional)
──────────────                     ─────────────────
edit, validate, preview            Gradle + SDK build-tools
selected preprocessing             IL2CPP / asset pipeline
signing, install                   returns an unsigned/signed APK
```

The boundary is deliberately explicit: a "build service" is allowed to exist, but
the editor must work without it, and no user action may silently upload project
data. If a remote build is ever added, it must be configured by the user, show
the exact files it would send, and be off by default.

## What is implemented now

- Project validation and compatibility reporting (`automation/`), which is stage
  1 and the prerequisite for every later stage.
- Managed project indexing (`managed/`), the in-memory model a build would start
  from.
- Runtime container (`native/` + Kotlin): lifecycle, surface, frame accounting,
  backend selection. This is not a builder; it is what a built artifact would run
  inside.

No stage above 1 is implemented, and no build is claimed.

## Measurement plan for the open questions

Before any of stages 3–6 is scheduled, record on a reference device (8 GB RAM,
UFS storage, mid-range ARM64 SoC):

| Question | Measurement | Fails if |
| --- | --- | --- |
| Does the NDK provide an ARM64 host toolchain? | Inspect NDK package contents, try `clang --target=aarch64-linux-android` on device | No host binaries for `aarch64` |
| Can IL2CPP conversion run in 8 GB? | Convert the smallest sample project, sample RSS and wall clock | OOM or > 20 min for a trivial project |
| Is Gradle usable on ARM64? | Try a minimal AGP build with a JRE built for ARM64 | Missing build-tools or unsupported JVM |
| Can asset conversion be done without Unity's binaries? | Prototype texture transcode for one format | Format coverage collapses |

Each result goes into `docs/` with the device name, OS build, battery state and
thermals, and either adds a stage to the roadmap or records it as `unsupported`
in `compat/`.

## Honest summary

A phone can edit, validate and run projects if the runtime question is resolved.
A phone producing a complete APK through Unity's own pipeline is the least likely
part of the whole programme, and the architecture keeps it optional on purpose.
