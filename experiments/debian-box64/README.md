# Debian ARM64 + Box64 experiment

Status: **not attempted**. No Unity Editor has been run through this path. This
directory contains the experiment's procedure and its evidence template, not a
result.

## Question

Can the Linux x86-64 Unity Editor run on an Android ARM64 device through a
Debian ARM64 userspace and Box64's x86-64 translation, well enough to open a
project?

The honest starting position is that nobody can answer this from first
principles. Box64 translates instructions; it does not provide a display server,
GPU drivers, a licensing handshake or the Editor's other Linux dependencies. Each
of those is a separate gate that can fail on its own.

## Why this stays isolated

Nothing in this directory is imported by the app, the native core or the build.
The experiment may only influence the main tree if it produces a reproducible
result, and then only through a documented decision, not through shared code.

## Legal and licensing constraints

- Use a legitimate Unity installation obtained from Unity. Do not redistribute
  Unity binaries, its libraries, its assemblies or a modified Editor.
- Activation, licensing and authentication must go through Unity's own
  mechanisms. Do not bypass them, and do not patch network or licence checks.
- Do not commit anything downloaded from Unity to this repository. The
  repository guard rejects Unity binaries and packaged builds; treat editor
  archives the same way.
- Record the licence tier used. A Personal licence and an Enterprise licence may
  behave differently behind a translation layer.

## Preconditions on the device

| Requirement | Why it matters |
| --- | --- |
| 64-bit ARM device with at least 8 GB RAM | The Linux Editor itself expects several GB; translation adds overhead |
| Termux or an equivalent terminal | Provides `proot` and a writable userspace |
| `proot-distro` with a Debian `arm64` rootfs | Gives the Editor a glibc userland; Android's bionic is not one |
| `box64` built for `arm64` | Translates the x86-64 Editor binaries |
| A display path | X11 through `termux-x11`/Xwayland, or a VNC server |
| Vulkan or OpenGL ES drivers reachable from the userspace | The Editor renders with the GPU; a CPU fallback is usually unusable |
| Network access for licensing | Activation and package resolution |

## Procedure

Each step records its own outcome. Stop at the first failure and write down the
exact message: "missing shared library", "GLFW error", "licence server
unreachable" and "illegal instruction" are different problems.

1. Record the environment.
   ```bash
   experiments/debian-box64/probe.sh --json > env.json
   ```
2. Install Debian ARM64 under `proot-distro` and confirm that a native ARM64
   binary runs inside it (`uname -a`, `python3 -c 'print(1)'`).
3. Confirm that Box64 runs a trivial x86-64 binary (`/usr/bin/hello` built for
   x86-64) inside the rootfs. This isolates Box64 from the Editor.
4. Install the Editor's documented Linux dependencies inside the rootfs
   (`libgl1`, `libglu1-mesa`, `libxcursor1`, `libxrandr2`, `libxi6`,
   `libgtk-3-0`, `libnss3`, `libasound2`, and whatever `ldd` reports next).
5. Start the display server, then launch `Unity` with a throwaway project and
   capture the first 200 lines of output, `ldd` of the Editor binary, and
   `vulkaninfo --summary` if available.
6. If the Editor starts, open an existing project, record time to first frame,
   memory use (`smem` or `/proc/<pid>/status`), and whether the Scene View draws.
7. If it does not start, classify the blocker: missing library, unsupported
   syscall under Box64, no GPU context, licensing, or performance.

## What would make this worth pursuing

A repeatable start of a supported Editor version on one named device, with the
Scene View rendering and a project opening, recorded with versions and logs. A
window that appears but cannot render is not a result.

## Technical risks, in order of likelihood

1. **GPU access from the userspace.** Android drivers are not packaged for
   Debian; getting a working Vulkan/GL context is the hard part, not Box64.
2. **Licensing.** The Editor requires activation; an offline or headless path
   may simply refuse.
3. **Missing display protocol.** The Editor is an X11/GTK application; a
   compositor is mandatory.
4. **Box64 gaps.** Specific instructions, `memfd`, `io_uring`, or threading
   behaviour may degrade or crash the Editor.
5. **Memory.** An 8 GB phone is the realistic floor, and swapping on Android is
   not the same as swap on a desktop.

## Alternatives if the Editor cannot run

- A desktop host compiles and imports; the device edits and runs. This is the
  conservative path and needs no emulation.
- Use Unity's official remote/hosted capabilities rather than translate a
  desktop Editor.
- Run only the Player on device (the portmaster-unity direction) and keep authoring
  elsewhere.

Record whichever path is chosen in `docs/roadmap.md`.
