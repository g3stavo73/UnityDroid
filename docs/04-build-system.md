# Build system: what a build actually requires

Building a Unity Android application is not "compile the C#". This document
separates the build into stages, states what each stage needs, and judges whether
it can run on an ARM64 phone. Nothing here is promised until it is measured on
hardware; the tables are a research plan, not a feature list.

## Feasibility ratings

| Rating | Meaning |
| --- | --- |
| Implemented | The stage exists in this repository and is tested |
| Plausible | No known platform obstacle; measurement still required |
| Unproven | Depends on licensed tooling or on resources that may not fit a phone |
| Improbable | The official tool distribution is not available for the target |

## Stage inventory

| ID | Stage | Input | Tool | On-device | Notes |
| --- | --- | --- | --- | --- | --- |
| S1 | Project load | `Assets/`, `ProjectSettings/`, `Packages/` | Scanner and managed index | Implemented (host) | Read-only in this tree |
| S2 | Script compilation (Mono) | `.cs` plus assemblies | Roslyn-class compiler | Plausible | The blocker is Unity's reference assemblies, which are licensed |
| S3 | Script compilation (IL2CPP) | `.cs` | Unity's `il2cpp` plus C++ generation | Unproven | Memory and time are open questions |
| S4 | Native compile | Generated C++, plugin sources | NDK clang (ARM64) | Plausible, heavy | Official NDK ships host-built LLVM binaries, not necessarily ARM64 hosts |
| S5 | Asset processing | Textures, shaders, audio | Unity pipeline plus codecs | Unproven | Requires Unity components; hardware codecs help validation, not conversion |
| S6 | Gradle packaging | Manifest, resources, native libs | JDK, Gradle, AGP, SDK build-tools | Improbable | AGP assumes a desktop JVM; build-tools are distributed for x86-64 hosts |
| S7 | Signing | APK | `apksigner` / `jarsigner` | Plausible | Pure cryptography; key management is the real concern |
| S8 | Install | APK | `PackageInstaller` | Works | Session-based install with user confirmation |

```mermaid
flowchart LR
    S1["S1 Load"] --> S2["S2 Compile (Mono)"]
    S1 --> S3["S3 Compile (IL2CPP)"]
    S2 --> S4["S4 Native compile"]
    S3 --> S4
    S1 --> S5["S5 Asset processing"]
    S4 --> S6["S6 Gradle packaging"]
    S5 --> S6
    S6 --> S7["S7 Signing"]
    S7 --> S8["S8 Install"]
```

S6 is the blocker for a fully local pipeline, and that is an observation about the
Android SDK distribution rather than a claim about Unity.

## Two shapes, one boundary

```text
Local (on the phone)                Remote (optional)
───────────────────                ──────────────────────────
edit, validate, preview            Gradle and SDK build-tools
selected preprocessing             IL2CPP and asset pipeline
signing, install                   returns an APK

            boundary: explicit, user-configured, off by default
```

Rules for the boundary:

1. The editor must work without any remote service. A build service is never a
   hidden dependency.
2. A remote build is configured by the user, not by the project.
3. Before sending anything, the exact file set and size must be shown.
4. No project data leaves the device without that confirmation.

## Implemented now

| Stage | State | Where |
| --- | --- | --- |
| S1 project load and validation | Implemented | `automation/`, `managed/` |
| Runtime container that a built artefact would run inside | Implemented | `native/`, `app/` |
| S2–S8 | Not attempted | — |

No build is claimed, and no stage above S1 has a code path.

## Measurement plan

Before any of S3–S6 is scheduled, record on a reference device (8 GB RAM, UFS
storage, mid-range ARM64 SoC):

| Question | Method | Fail criterion | Recorded in |
| --- | --- | --- | --- |
| Does the NDK provide an ARM64 host toolchain? | Inspect the package; run `clang --target=aarch64-linux-android` on device | No host binaries for `aarch64` | `04-build-system.md` and an ADR |
| Can IL2CPP convert inside 8 GB? | Convert the smallest sample project; sample RSS and wall clock | Out of memory or over 20 minutes for a trivial project | Record plus measurement log |
| Is Gradle usable on ARM64? | Minimal AGP build with an ARM64 JRE | Missing build-tools or unsupported JVM | Record plus ADR |
| Can asset conversion work without Unity binaries? | Prototype one texture transcode | Format coverage collapses | Record plus ADR |
| Is signing and installing practical? | Sign and install a trivial APK through `PackageInstaller` | User flow unusable | Record |

Every result names the device, the OS build, battery state and thermals. A
measurement that fails produces a record with `unsupported`, not silence.

## Summary

A phone can plausibly edit and validate projects, and can run them once the
runtime gate is resolved. Producing a complete APK through Unity's own pipeline
on the phone is the least likely part of the programme, which is why the
architecture keeps it optional.
