# Roadmap

Milestones are ordered by dependency, not by ambition. Each one ends with exit
criteria a stranger can check without reading the code.

## Status

Development stopped before any milestone closed. The project as specified is not
viable: the device evidence below was never produced, and the editor path
depends on Unity components that cannot be redistributed. The table records the
state at the point work stopped.

| Milestone | State | Blocked by |
| --- | --- | --- |
| M0 Foundation | Halted | Android build and device test not yet executed |
| M1 Project workspace on device | Not started | M0 |
| M2 Real graphics | Halted: GLES3 renderer implemented, never verified on a device | M0 device test |
| M3 Runtime boundary | Not started | Gates G1 and G2 |
| M4 Editing | Not started | M1, gate G3 |
| M5 Build | Not started | Gate G4, M4 |

## M0 — Foundation

**Goal:** prove the container and the validation pipeline, on the host and on a
device.

**Delivered:** portable C++ core with 69 tests, a handle registry that makes concurrent
close safe, JNI bridge, Kotlin app shell, SAF import staged atomically, scene
reader, artifact inspector, Kotlin unit tests, instrumented test, Python
validator with 88 tests, Kotlin JVM tests for import and integrity, an
on-device project summary,
compatibility records and schema, managed project index, documentation set, CI.

**Exit criteria:**

| # | Criterion | State |
| --- | --- | --- |
| 1 | `bash scripts/build-native.sh` passes and the PoC exits `0` | Met |
| 2 | `cd automation && python3 -m pytest` passes (88 tests) | Met |
| 3 | `gradle :app:assembleDebug` produces an ARM64-only APK | Not executed here; CI job |
| 4 | The instrumented JNI test passes on one physical device, and the result is recorded in `docs/` with device and OS build | Not executed |

M0 closes only when criteria 3 and 4 have records. Until then the project claims
"implemented, unverified" for everything Android.

## M1 — Project workspace on device

**Goal:** import, list and inspect real projects on the phone.

**Deliverables:** project list UI, project view showing the validation report,
on-device representation of the scan, storage of the current project selection.

**Exit criteria:**

- Importing a real 2022.3 project preserves every `.meta` file byte for byte,
  verified by hash comparison on the device.
- The on-device report matches the host report for the same project, except for
  the root path.
- Opening a 2 000-asset project takes under five seconds on the reference device.
- Cancelling the SAF picker or importing a non-project folder produces a clear
  message, not an empty workspace.

## M2 — Real graphics

**Goal:** replace the Choreographer-driven CPU loop with a real render loop.

**Delivered so far:** a dedicated render thread with lifecycle, timing and
device-loss recovery (`render_loop.cpp`), one renderer per session
(`render_host.cpp`), and an EGL/OpenGL ES 3 backend that creates a real context,
compiles a program and presents a deterministic triangle (`gles_device.cpp`).
The JNI and Kotlin surface path is wired: attaching, detaching, resizing,
suspending and resuming follow the Android surface lifecycle. The arm64 library
links `libEGL.so` and `libGLESv3.so`. None of it has rendered a frame on a
device yet, so the status is **implemented, unverified**.

**Remaining:** Vulkan backend, rotation/background stress test, ten-minute
thermal recording, and the device evidence that turns the above into "verified".

**Exit criteria:**

- A clear-colour frame is presented from the render thread on both backends.
- Fifty rotation and background/foreground cycles produce zero rejected
  transitions.
- Frame timing over ten minutes is recorded with thermals and battery level.
- A device whose Vulkan driver is broken fails visibly with its reason recorded.

## M3 — Runtime boundary

**Goal:** define the seam a licensed player plugs into, without bundling one.

**Deliverables:** documented interface for library loading, asset provider, input,
audio and lifecycle; a mock player implementing it; loader policy.

**Dependencies:** gates G1 and G2 from [00-feasibility.md](00-feasibility.md).

**Exit criteria:**

- The interface is documented and covered by tests against the mock player.
- No Unity binary is present in the repository or in any build artefact.
- A user-supplied artefact can be started through the interface *if* G2 permits
  it. If G2 refuses, M3 records the gate as blocking rather than working around it.

## M4 — Editing

**Goal:** modify scenes, components and assets and save them back without losing
data.

**Deliverables:** scene view, hierarchy, inspector, console, text asset editing,
serialisation round-trips that preserve GUIDs and unknown fields.

**Dependencies:** M1, gate G3.

**Exit criteria:**

- Open → save → reopen of a scene produces a byte-identical file, or a diff whose
  every change is explained in the pull request.
- Fields the editor does not understand survive a round trip.
- Edits are refused while the project index reports duplicate or invalid GUIDs.
- A Unity-produced project reopens in Unity after editing, with no missing
  references (recorded per line).

## M5 — Build

**Goal:** produce an installable APK using only stages that measurement supports.

**Deliverables:** whatever the measurement plan in
[04-build-system.md](04-build-system.md) justifies, plus an optional,
user-configured remote path.

**Exit criteria:**

- Every build stage is recorded as `verified`, `unsupported` or `not_attempted`
  with evidence.
- A local build either works end to end on the reference device, or the record
  states which stage makes it impossible and why.
- Any remote path shows the exact payload before sending it and is off by default.

## Out of scope

- A new engine or runtime that executes Unity content without Unity's software.
- 32-bit ARM and x86 Android targets.
- Desktop-class editor parity on a phone-sized screen.
- Bundling, downloading or redistributing Unity binaries at any point.

## Change control

A milestone is closed by a pull request that updates this table, the exit-criteria
states, `compat/records/` and the affected documentation. Closing a milestone
without a record is not allowed, and a milestone is never marked done because the
code compiles.
