# Reference audit: portmaster-unity

Repository: <https://github.com/wild1walker/portmaster-unity> (MIT, checked
2026-11-28). This is a study of the project, not a dependency.

## What it is

Tools for porting Unity games to ARM64 Linux handhelds that run PortMaster. It
runs Unity's own Android player binaries on glibc Linux, with no Android and no
emulator, and converts the game's desktop data on the device at first launch.

Its own description of the routes it supports:

| Route | Input | How it runs |
| --- | --- | --- |
| A | Mono build for Linux/macOS | Unity's ARM64 Android player plus the game assemblies on Unity's aarch64 Mono |
| B | Mono build for Windows only | Same, with Direct3D 11 shaders translated to OpenGL ES |
| C | Mono build | Unity's ARM64 IL2CPP Android player, IL2CPP run on a desktop or on the device |
| D | Android build (APK/XAPK/AAB) | The game's own `arm64-v8a` player, unconverted |
| E | Linux x86-64 build | The game's Linux player under box64, roughly half the frame rate |

The repository contains no Unity files and no game files. A port's `donor/`
folder carries a small game the porter built with the same Unity version, and the
player is extracted from that at setup time.

## Observations that transfer to UnityDroid

### 1. The list of interfaces a Unity player expects

`runtime/android/` contains adapters for exactly the platform services that a
Unity Android player consumes. That list is a ready-made integration checklist:

- `asset_manager.c` — `AAssetManager` lookups into the APK
- `native_window.c` — `ANativeWindow` and buffer geometry
- `egl_glue.c` — EGL surface/context creation
- `choreographer.c` — frame callbacks
- `looper_input_sensor.c` — `ALooper`, input queue, sensor plumbing
- `opensles.c`, `sles_min.h` — OpenSL ES audio
- `media_ndk.c` — `AMediaCodec`/`AMediaExtractor`
- `log_shim.c` — `android/log.h`
- `shim_tables.c`, `android_shims.h` — the tables that bind them together

On Android these are provided by the OS. The transferable value is therefore not
the code but the *contract*: our device tests should exercise asset lookup,
window resize, EGL/Vulkan surface loss, input delivery, audio device changes and
log routing, because those are the places where a player fails first.

### 2. Initialization order matters and is version-specific

The project documents per-line compatibility
(`docs/compat/unity-2017.4.40f1.md` … `unity-6000.md`) and routes differ by
version: 2017.4 Mono needs a 32-bit/64-bit story, 2021.2+ Windows builds get
their class libraries swapped, IL2CPP needs a matching `libil2cpp`.

Lesson recorded in our model: compatibility is scoped per Unity line, and a
new line starts as `unknown` until a test exists. Our records do not import
their results; their evidence was produced on Linux routes and does not apply.

### 3. Metadata and asset conversion is a first-class problem

`setup-rs/` (the `pmu` tool) performs texture decoding and re-encoding (ASTC,
crunch, BCn), shader translation (HLSLcc, SPIRV-Cross) and asset rewriting. That
whole pipeline exists because a desktop build's data does not match what the
Android player expects.

For UnityDroid this is a milestone 3+ concern, and only for projects whose
content was not already built for Android. It is also where the most subtle
compatibility bugs live, so no such conversion may happen implicitly during
import. Our importer copies bytes and refuses to rewrite metadata.

### 4. JNI is surveyed, not assumed

`runtime/jni/include/jni.h` (AOSP, Apache-2.0) plus `tools/re/jnicover.c` show the
project mapping which JNI entry points the player actually calls. On Android the
header and the VM are provided, so the transferable part is the idea of measuring
the surface a player depends on instead of guessing.

## What does not transfer

| Reference component | Why it is irrelevant on Android |
| --- | --- |
| `libhybris` (Apache-2.0 submodule) and `runtime/loader/hybris_compat.c` | Exists to load bionic-linked Android libraries into a glibc process. Android has bionic already. |
| `runtime/android/*` shims | They emulate NDK services that Android provides natively. |
| `tools/box64/*` | x86-64 translation; out of scope and contrary to the native-first goal. |
| `tools/mono64/*` (patched Mono for aarch64) | Only needed to run desktop Mono assemblies on a player that expects IL2CPP or Android Mono; a licensing and maintenance burden we should not inherit. |
| `tools/donor/*`, `get-editor.sh` | Depot download of Unity editors and donor APK extraction. Cannot be part of a project that must not redistribute Unity binaries. |
| `setup-rs` texture/shader conversion | Not needed for projects that ship Android-ready content; pulling it in early would hide rather than solve format gaps. |

## Licence findings

- The repository is MIT. Reusing its code would be legal with attribution, but
  the components that would be tempting are the ones least applicable on Android.
- Third-party code it bundles (see its `THIRD_PARTY.md`) includes libhybris
  (Apache-2.0), AOSP `jni.h` (Apache-2.0), stb_vorbis (public domain/MIT),
  astc-encoder (Apache-2.0), Pillow (HPND), texture2ddecoder (MIT), Arm
  optimized-routines (MIT), libvpx (BSD-3-Clause with patent grant) and a
  public-domain bitmap font. None of these are in this repository.
- The Unity player binaries the project operates are not covered by its MIT
  licence. Their use depends on Unity's terms, and that is the same gate (G1/G2
  in `docs/00-feasibility.md`) that governs our runtime milestone.

## Conclusions carried into this repository

1. Treat `portmaster-unity` as a specification of failure modes, not as a source
   of code.
2. Test the platform contracts it had to reimplement: assets, window, EGL/Vulkan,
   input, audio, logs.
3. Keep compatibility per Unity line and per evidence. Its per-version documents
   are the model; its results are not our results.
4. Do not ship, download or bundle Unity binaries at any point. If a licensed
   player is ever used, it must be supplied by the user under their own licence,
   and that decision belongs to gate G2.
