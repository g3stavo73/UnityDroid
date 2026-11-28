# Running Unity on Android: what is possible, what is not

**Audience:** anyone asking "can UnityDroid run Unity on a phone?". **Purpose:**
separate four different meanings of "port Unity", give the root cause that
decides each one, and state what this repository has actually built.

Status vocabulary is fixed: **implemented** (code plus an executing test),
**unverified** (code exists, nothing ran it on the target), **not attempted** (no
code, no promise).

## The four things "port Unity" can mean

| Meaning | Decided by | UnityDroid's position |
| --- | --- | --- |
| Run a player that Unity's Android exporter produced | Unity already targets Android ARM64; the platform runs one app per process | **Supported route.** Validate, inspect, then install/launch the artifact the developer built |
| Run Unity's Linux ARM64 player inside Android | glibc versus bionic, desktop GL versus Android EGL, GPU node permissions | **Not attempted.** Analysis only, see below |
| Run the official Unity Editor itself | Editor exists only for x86-64 Windows, macOS and Linux, is closed source, and needs a licence | **Not attempted and not promised** |
| Edit Unity projects on the device | Serialisation formats, `.meta`/GUID invariants, asset import | **Partially implemented.** Read-only project and scene understanding today |

A claim that "UnityDroid runs Unity" means the first row and nothing else. The
other three are stated separately because they fail for different reasons.

## Route 1: the player Unity's exporter produces

Root cause of the difficulty is not graphics or ARM64. Unity's Android exporter
already emits `arm64-v8a` APKs containing `libunity.so`, `libil2cpp.so` and
`assets/bin/Data`, built against Android's bionic libc, JNI and EGL. That is the
exact environment an Android device provides, so no translation layer is needed.

What is missing is everything around it:

- knowing whether a project can be built at all (version, packages, scripting
  backend, missing metadata);
- driving the user's own Unity installation, SDK, NDK, JDK and Gradle;
- checking the resulting artifact before installing it (right ABI, both player
  libraries present, data folder present).

UnityDroid implements the first and third parts and plans the second
([build system](04-build-system.md)).

```text
UnityDroid (Android)                Developer's build host (licensed Unity)
  validate project  ───────────────▶ Unity batch mode + Gradle
  build plan        ◀─────────────── APK
  inspect artifact  ───────────────▶ arm64-v8a? libunity.so? assets/bin/Data?
  install / launch
```

Artifact inspection is implemented in `automation/unitydroid_automation/artifacts.py`
and exposed as `python3 -m unitydroid_automation inspect <apk-or-so>`: it reads
the ELF header, machine, class, type, `SONAME` and `DT_NEEDED` list, or the zip
directory of an APK, and answers "does this package contain an arm64-v8a Unity
player". What remains **unverified** is a run against a real Unity-built APK and a
launch on hardware: neither a Unity licence nor a device exists in this project's
CI.

## Route 2: Unity's Linux ARM64 player on Android

Unity publishes Linux players for x86-64 and, for some versions, ARM64. Those
binaries link glibc, `libX11`, desktop GL and desktop Vulkan loaders. Android has
none of those: it uses bionic, has no X11, and exposes EGL instead of GLX/desktop
GL.

Three ways out, with their real costs:

| Approach | What it needs | Cost | Verdict |
| --- | --- | --- | --- |
| Debian ARM64 userspace under proot/chroot | glibc, X11 or a Wayland shim, a GL/Vulkan implementation, vendor GPU nodes | CPU translation overhead is small; GPU is the blocker. Unprivileged apps usually cannot open the vendor render node, so rendering falls back to software (llvmpipe), measured in single-digit FPS for 3D | Plausible for 2D or very light content; not attempted |
| Box64/FEX emulation of an x86-64 player | The player plus an x86-64 glibc tree | 5–20× CPU slowdown on top of the above; JIT requires W^X pages that modern Android restricts | Not attempted; only relevant when no ARM64 build exists |
| Recompiling the player for bionic | Unity's engine sources | Source is not available | Not possible |

This is the territory the reference project covers
([portmaster-unity audit](03-reference-portmaster-unity.md)). It runs Unity Linux
players on ARM Linux handhelds, where glibc, X11 and GPU access already exist.
Android is a different substrate: some shims there are unnecessary, and the ones
that matter (GPU access, glibc) are exactly the ones Android does not give an
ordinary app.

## Route 3: the official Unity Editor on the device

The editor ships only for x86-64 Windows, macOS and Linux. On a phone it would
have to run under user-mode x86-64 emulation inside a Debian ARM64 userland, with
X11 forwarding to an Android display server, several gigabytes of RAM and a
GPU path through emulation. Nothing in this repository attempts that, and the
project does not claim the official editor runs on Android. Any statement that it
does would be unsupportable without a demonstration.

There is also a licence gate that no technical trick removes: editor activation
requires the developer's own Unity account and entitlement. UnityDroid must never
ship, wrap or redistribute Unity editor binaries, activation data, or decrypted
player assets. The repository guard in CI rejects committed Unity binaries for
that reason.

## Route 4: an editor for Unity projects, built on Android

This is the part that is genuinely under construction and testable without Unity
installed. Implemented today:

| Capability | Status | Evidence |
| --- | --- | --- |
| Project structure and version reading | Implemented | `automation/unitydroid_automation/project.py`, `test_project_scan.py` |
| GUID / `.meta` integrity, duplicate and orphan detection | Implemented | same, invariants I1–I5 in [compatibility model](02-compatibility-model.md) |
| Text scene/prefab reader: object table, GameObject/component links, Transform hierarchy, dangling references | Implemented | `automation/unitydroid_automation/scene.py`, `test_scene.py` |
| Scene and prefab references resolved against the project index, with script type checks | Implemented | `automation/unitydroid_automation/project.py`, `test_scene_project.py` |
| On-device integrity summary shown after import | Implemented (logic), unverified on device | `app/src/main/java/dev/unitydroid/project/ProjectSummary.kt` |
| EGL + OpenGL ES 3 renderer with a dedicated thread and device-loss recovery | Implemented, unverified on device | `native/src/gles_device.cpp`, `native/src/render_loop.cpp` |
| Vulkan renderer | Not attempted | — |
| Byte-exact import of a project tree with atomic placement | Implemented (logic), unverified on device | `app/src/main/java/dev/unitydroid/project/WorkspaceStore.kt`, `ProjectPathPolicyTest`, `ImportBudgetTest` |
| Editing and writing serialised YAML back | Not attempted | — |
| Asset import (textures, models, audio into Unity's internal formats) | Not attempted | Requires Unity's importers |
| Running Bee, IL2CPP and Gradle on the device | Not attempted | [build system](04-build-system.md) records the open questions |

The scene reader is deliberately strict: it parses the subset Unity writes, and
reports anything else (`untyped_document`, `dangling_reference`,
`duplicate_file_id`) instead of guessing. Binary scene serialisation is refused
with a clear message rather than half-read.

## What would move this forward, in order

1. Run the instrumented suite on real ARM64 hardware
   (`gradle :app:connectedDebugAndroidTest`). Nothing in the device contract is
   verified until this happens.
2. Feed the artifact inspector a real APK exported by a licence holder and record
   the result in `compat/records/`. The inspector's ELF and zip logic is tested
   against synthetic and host-built objects; a real Unity package is the missing
   evidence.
3. Measure a proot Debian ARM64 session on a device: CPU translation overhead,
   memory ceiling, and whether the vendor GPU node can be opened. That measurement
   decides whether Route 2 is viable for any content class, and it is a
   measurement, not a claim.
4. Extend the scene reader to materials, prefabs and animation clips, then add a
   writer with round-trip tests against Unity's own output.

## Honest summary

- Unity players **built for Android** already run on Android. UnityDroid's job is
  validation, build orchestration and safe installation; that is what it builds.
- Running **Linux** Unity players on Android is possible only through a glibc
  userland and, realistically, software rendering. It is unmeasured here.
- The **official Unity Editor** does not run on Android in this project, and no
  claim is made that it does.
- Project **compatibility** work — metadata, GUIDs, scenes — is real, tested, and
  continues.
