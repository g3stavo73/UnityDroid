# Reference audit: portmaster-unity

Study of <https://github.com/wild1walker/portmaster-unity> (MIT). This is a
reference, not a dependency: no code from it is present in this repository.

## Scope and method

Reviewed on 2026-11-28 against the default branch: the README, `THIRD_PARTY.md`,
the documentation index, and the `runtime/`, `tools/` and `setup-rs/` directory
listings. Individual source files were inspected only where the documentation
described behaviour that matters for Android. This is a design audit, not a code
review, and it makes no claim about correctness of that project's code.

## Fact sheet

| Item | Value |
| --- | --- |
| Purpose | Port Unity games to ARM64 Linux handhelds running PortMaster |
| Method | Run Unity's own Android player binaries natively on glibc Linux, converting desktop game data on the device |
| Licence | MIT for the repository; bundled third-party code under its own licences |
| Unity content | None included; a port's `donor/` folder carries a small game built with the same Unity version, from which the player is extracted |
| Stated limitation | No editor, no project creation, no Android support |
| Language | Predominantly C, with Rust tooling, C# patcher tooling and shader conversion |

## Routes it supports

| Route | Input | How it runs |
| --- | --- | --- |
| A | Mono build for Linux or macOS | Unity's ARM64 Android player plus the game assemblies on Unity's aarch64 Mono |
| B | Mono build for Windows only | Same, with Direct3D 11 shaders translated to OpenGL ES |
| C | Mono build | Unity's ARM64 IL2CPP Android player, IL2CPP run on a desktop or on the device |
| D | Android build (APK, XAPK, AAB) | The game's own `arm64-v8a` player, unconverted |
| E | Linux x86-64 build | The game's Linux player under box64, roughly half the frame rate |

The spread of routes is itself the most useful finding: a Unity player's
expectations differ by Unity line, by scripting backend and by the platform the
build came from. UnityDroid must scope compatibility per line for the same reason.

## What transfers to UnityDroid

### 1. The interface checklist

`runtime/android/` contains adapters for exactly the platform services a Unity
Android player consumes:

| Reference file | Service | Status on Android |
| --- | --- | --- |
| `asset_manager.c` | `AAssetManager` lookups into the APK | Provided by the NDK |
| `native_window.c` | `ANativeWindow`, buffer geometry | Provided by the NDK |
| `egl_glue.c` | EGL surface and context creation | Provided by the NDK |
| `choreographer.c` | Frame callbacks | Provided by `AChoreographer` |
| `looper_input_sensor.c` | `ALooper`, input queue, sensor plumbing | Provided by the NDK |
| `opensles.c`, `sles_min.h` | OpenSL ES audio | Provided by the platform |
| `media_ndk.c` | `AMediaCodec`, `AMediaExtractor` | Provided by the NDK |
| `log_shim.c` | `android/log.h` | Provided by the NDK |
| `shim_tables.c`, `android_shims.h` | Binding tables for the above | Not needed |

The value is the *contract*, not the code. Each row becomes a device test
obligation: asset lookup, window resize, EGL/Vulkan surface loss, input delivery,
audio device changes and log routing are where a player fails first.

### 2. Initialisation order is version-specific

The project keeps a compatibility document per Unity line in its own
`docs/compat/` directory, from 2017.4 to 6000. The details differ per line; the
structure of the claim does not.

Taken into this repository: a new Unity line starts as `unknown` until a test
exists, and evidence from a Linux route is not evidence for an Android route.

### 3. Asset conversion is a first-class problem

`setup-rs/` (`pmu`) decodes and re-encodes textures (ASTC, crunch, BCn),
translates shaders (HLSLcc, SPIRV-Cross) and rewrites asset bundles. The pipeline
exists because desktop data does not match what an Android player expects.

Taken into this repository: conversion is a milestone M4+ concern, only for
content not already built for Android, and never implicit during import. That is
why import copies bytes and the validator reports rather than repairs.

### 4. JNI usage is measured, not assumed

`runtime/jni/include/jni.h` (AOSP, Apache-2.0) and `tools/re/jnicover.c` show an
approach of surveying which JNI entry points the player actually calls. Android
provides the header and the VM, so the transferable idea is the measurement
discipline, not the file.

## What does not transfer

| Reference component | Why it is irrelevant on Android |
| --- | --- |
| `libhybris` and `runtime/loader/hybris_compat.c` | Loads bionic-linked Android libraries into a glibc process; Android already runs bionic |
| `runtime/android/*` shims | Emulate NDK services that the platform provides |
| `tools/box64/*` | x86-64 translation; contrary to the native-first goal |
| `tools/mono64/*` | Patched aarch64 Mono for desktop assemblies; a licensing and maintenance burden we should not inherit |
| `tools/donor/*`, `get-editor.sh` | Editor depot download and donor APK extraction; cannot exist in a project that must not redistribute Unity binaries |
| `setup-rs` texture and shader conversion | Only needed for non-Android content; pulling it in early would hide format gaps instead of solving them |

## Side-by-side comparison

| Concern | portmaster-unity | UnityDroid on Android |
| --- | --- | --- |
| Operating system | glibc Linux handheld | Android (bionic, framework present) |
| Android framework services | Reimplemented as shims | Provided by the platform |
| JVM | Emulated surface for the player | Real ART runtime |
| Application lifecycle | Must be synthesised | Delivered by the activity |
| Player | Extracted from donor builds at setup | Requires gate G2 before any use |
| Distribution | Port zip plus user-supplied game | APK; no Unity content bundled |
| Editor | None | In scope (M4) |

## Licence findings

- The repository is MIT. Reuse would be legal with attribution, but the components
  that look reusable are the ones least applicable on Android.
- Its `THIRD_PARTY.md` records libhybris (Apache-2.0), AOSP `jni.h`
  (Apache-2.0), stb_vorbis (public domain or MIT), astc-encoder (Apache-2.0),
  Pillow (HPND), texture2ddecoder (MIT), Arm optimized-routines (MIT), libvpx
  (BSD-3-Clause with patent grant) and a public-domain bitmap font. None of these
  are present in UnityDroid.
- The Unity player binaries the project operates are **not** covered by its MIT
  licence. Their use depends on Unity's terms, which is exactly gate G2 in
  [00-feasibility.md](00-feasibility.md).

## Open questions for gate G2

1. Does a user-supplied licensed player permit instrumentation of its
   initialisation sequence (logging, symbol survey, timing)?
2. Does loading a player inside a different host application count as
   redistribution or as ordinary use of the user's copy?
3. Which Unity lines are excluded by the answer to (1) due to technical
   protection measures or event-based restrictions?

These questions belong to legal review. Engineering can prepare the evidence but
cannot answer them.

## Actions carried into this repository

1. Treat the project as a specification of failure modes, not a source of code.
2. Turn the shim table into device test obligations.
3. Keep compatibility per Unity line and per evidence.
4. Never ship, download or bundle Unity binaries. A licensed player, if ever
   used, is supplied by the user, and only if G2 allows it.
