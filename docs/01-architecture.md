# Architecture

## Goals

The layout exists to satisfy five requirements:

1. Run natively on ARM64 Android, without emulating a desktop.
2. Keep project files compatible with Unity: same layout, same `.meta` files,
   same GUIDs.
3. Keep the runtime and the editor separable, so a defect in one cannot block
   the other.
4. Make every claim testable on a machine with no Unity installation.
5. Isolate everything that depends on a Unity licence, so the rest can ship
   independently of gates G1 and G2.

## System context

```mermaid
flowchart TB
    subgraph App["Android application (Kotlin)"]
        Activity["UnityDroidActivity"]
        SurfaceView["RuntimeSurfaceView"]
        Workspace["WorkspaceStore (SAF import)"]
        Session["RuntimeSession + NativeRuntime"]
    end

    subgraph Core["Runtime core (C++17, portable)"]
        Lifecycle["LifecycleMachine"]
        Selector["SelectBackend"]
        Overlay["OverlaySurface"]
        Report["Session report"]
    end

    subgraph Tooling["Repository tooling"]
        Validator["Python validator and assessment"]
        Records["compat/records"]
        Index["C# project index"]
    end

    Device["Android surface, input, audio, assets"]
    Project["Unity project on disk"]

    Activity --> SurfaceView
    SurfaceView --> Session
    Session --> Lifecycle
    Lifecycle --> Selector
    Lifecycle --> Overlay
    Lifecycle --> Report
    Device --> SurfaceView
    Workspace --> Project
    Project --> Validator
    Records --> Validator
    Validator --> Index
```

## Layers and responsibilities

| Layer | Language | Owns | Must not do | State |
| --- | --- | --- | --- | --- |
| Application shell | Kotlin | Activity lifecycle, surfaces, input, permissions, Storage Access Framework, notifications, background policy | Parse Unity files; decide lifecycle legality | Implemented, unverified on device |
| Runtime core | C++17 | Lifecycle state machine, backend selection, frame accounting, overlay geometry, session report | Call Android APIs; assume a GPU exists | Implemented, host-tested |
| Platform bridge | C++ + JNI | Handle table, string conversion, null safety | Contain logic the host tests cannot reach | Implemented, unverified on device |
| Graphics backends | C++ on Vulkan / OpenGL ES 3 | Surface and context creation, swapchain, context-loss handling | Render the editor's own UI (that is Android views today) | Selection and failure paths only (M2) |
| Managed editor model | C# (.NET 8) | Version parsing, `.meta` model, project index | Write files before the index confirms GUID uniqueness | Implemented, unverified |
| Automation | Python 3.11+ | Validation, GUID integrity, compatibility reports, CI gates | Run on device as part of normal execution | Implemented, tested |

The C++ core is compiled twice: by the NDK into `libunitydroid.so`, and by any
host C++17 compiler into `unitydroid-poc` plus the unit tests. That duplication is
deliberate: it is what makes lifecycle and overlay behaviour verifiable in CI.

## Module map

| Path | Responsibility |
| --- | --- |
| `native/include/unitydroid/lifecycle.hpp` | State and event enums, transition result, `LifecycleMachine` |
| `native/include/unitydroid/renderer.hpp` | `GraphicsBackend`, `GraphicsCapabilities`, backend preference |
| `native/include/unitydroid/overlay.hpp` | Projection matrices, `OverlaySurface` (RGBA buffer, checksum, PPM) |
| `native/include/unitydroid/session.hpp` | `RuntimeSession`: the single object the platform layers talk to |
| `native/include/unitydroid/version.hpp` | Version string and `kBridgeApiVersion` |
| `native/src/` | Implementations, standard library only |
| `native/jni/unitydroid_jni.cpp` | JNI entry points; compiled only when `ANDROID` is defined |
| `native/poc/main.cpp` | Host driver, argument parsing, exit criteria |
| `native/tests/` | Unit tests plus a minimal assertion harness |
| `app/src/main/java/dev/unitydroid/runtime/` | JNI declarations, session wrapper, surface view, capability probe |
| `app/src/main/java/dev/unitydroid/project/` | SAF import into app-private storage |
| `app/src/main/java/dev/unitydroid/ui/` | Activity, status overlay, menu |
| `managed/src/UnityDroid.Managed/` | `UnityVersion`, `AssetMeta`, `ProjectIndex` |
| `automation/unitydroid_automation/` | `unity_version`, `project`, `compat`, `report`, `cli` |

## Lifecycle contract

The runtime mirrors the Android activity and surface callbacks. Every transition
is recorded with a timestamp, the event, the resulting state and whether it was
accepted. Rejections are data, not exceptions: Android delivers callbacks in
orders that look wrong on paper but occur in practice, such as `onResume` before
the surface exists.

| Event | Allowed from | Result |
| --- | --- | --- |
| `Initialize` | `uninitialized` | `initialized` |
| `Configure` | `initialized`, `configured` | `configured` |
| `SurfaceCreated` | `configured`, `surface_ready` | `surface_ready` |
| `SurfaceResized` | `surface_ready`, `running`, `suspended` | unchanged |
| `SurfaceLost` | `surface_ready`, `running`, `suspended` | `configured` |
| `Resume` | `surface_ready`, `suspended`, `running` | `running` |
| `Pause` | `surface_ready`, `running`, `suspended` | `suspended` |
| `Stop` | anything except `stopped` | `stopped` (terminal) |
| `Fail` | anything except `stopped` | `failed` |

```mermaid
stateDiagram-v2
    [*] --> Uninitialized
    Uninitialized --> Initialized: Initialize
    Initialized --> Configured: Configure
    Configured --> SurfaceReady: SurfaceCreated
    SurfaceReady --> Running: Resume
    Running --> Suspended: Pause
    Suspended --> Running: Resume
    SurfaceReady --> Suspended: Pause
    SurfaceReady --> Configured: SurfaceLost
    Running --> Configured: SurfaceLost
    Suspended --> Configured: SurfaceLost
    Running --> Failed: Fail
    Stopped --> [*]
```

Duplicate events are accepted where Android can deliver them twice: repeated
`SurfaceCreated`, `Resume` and `Pause` keep the current state. `Fail` is accepted
from every state except `stopped`, including `uninitialized`, because
initialisation can fail before the first transition. The diagram omits those
edges for readability; the table above is authoritative and is what the tests
encode.

Rules that follow:

- Frames advance only while the state is `running`. Ticks received while
  suspended or stopped are counted in `ticks_while_inactive`, so a misbehaving
  frame driver is visible in the report instead of silently ignored.
- `Stop` is terminal. Re-initialising requires a new session, which matches an
  Android activity being recreated.
- `SurfaceLost` returns the runtime to `configured` but keeps the session alive,
  so a rotation does not reload project data.

## Threading

| Work | Thread | Reason |
| --- | --- | --- |
| Activity and surface callbacks | Main | Required by the platform |
| Native session calls | Main (current PoC) | The core is cheap and lock-free; one thread removes a class of races while the contract is being proven |
| Project import | `Dispatchers.IO` | Blocking file copies must not stall the frame loop |
| Game render loop (future) | Dedicated render thread | Milestone M2: the game surface needs its own thread and EGL/Vulkan context; the state machine already models the handoff |

`RuntimeSession` has no global state and no internal locks. Each session is
single-threaded by contract; when the render thread arrives, calls will be
marshalled onto it rather than making the core thread-safe.

## Frames and errors

- A frame is `Tick(timestamp_seconds)`. The timestamp is supplied by the caller
  (`Choreographer` frame time on Android, the driver on the host), so the core
  never reads a clock and stays deterministic.
- `FrameStats` records the frame count, the number of ticks rejected because the
  runtime was not running, the first and last timestamps, and the average frame
  time.
- Errors take one of two forms. A rejected event is appended to the log with its
  reason and leaves the state unchanged. A fatal condition (no usable graphics
  backend, invalid surface size) moves the session to `failed` with the reason
  recorded. Nothing is swallowed, and nothing falls back silently.
- Backend fallback happens at selection time, not after a failure: if Vulkan is
  advertised it is chosen, and a Vulkan failure is visible as a failure. Silent
  fallback would hide the driver problem the user needs to know about.

## Graphics: two consumers, two requirements

| Consumer | Requirement | Current implementation |
| --- | --- | --- |
| Game surface | Vulkan first, GLES3 fallback; context loss handling; render thread | Backend selection and failure paths implemented; device swapchain not implemented (M2) |
| Editor overlay | Grid, safe area, selection and handles at stable pixel positions | CPU `OverlaySurface` with deterministic checksum and PPM output |

The CPU overlay is not a placeholder for the game renderer. It exists so overlay
output can be asserted pixel by pixel in CI, on a device, without a screenshot
service. `OverlayProjection` maps overlay pixel space (origin top-left) to clip
space; `Orthographic` provides the equivalent for world-space editing. Both are
tested against their corners.

## Storage and permissions

- No storage permission is declared. The user selects one tree with
  `ACTION_OPEN_DOCUMENT_TREE`, and the app requests a persistable read grant.
- A project is copied byte for byte into app-private storage. `.meta` files are
  copied untouched, because rewriting them is the fastest way to break GUID
  references.
- Root is never required and never used. A project outside the granted tree is
  simply not visible.
- Import reports whether `Assets/` and `ProjectSettings/ProjectVersion.txt` were
  found, so a folder that is not a Unity project is identified immediately
  instead of producing a confusing empty workspace.

## Extension points

| To add | Change |
| --- | --- |
| A graphics backend | Extend `GraphicsBackend`, `SelectBackend`, then implement the surface and context layer behind the session |
| A new platform event | Add a `RuntimeEvent`, a row in the contract table, an allowed-source rule and tests |
| A new project check | Add a code to `docs/02-compatibility-model.md`, implement in `project.py`, add a test and a fixture defect |
| A player integration | Implement the assets/input/audio/lifecycle boundary behind `RuntimeSession`; gated by G2 |
| A new editor surface | Add an Android view or a C++ overlay pass; keep game output and editor output separate |

## Deliberate gaps

- No scene loader or serialiser. Reading Unity YAML into editable objects is an
  M4 concern, and the format is versioned per Unity line.
- No Vulkan or EGL implementation. The enum, policy, failure paths and tests
  exist; the device swapchain does not.
- No package resolution. `Packages/manifest.json` is read and reported, not
  resolved.
- No build pipeline. [04-build-system.md](04-build-system.md) lists the stages
  and the measurements that must precede any promise.
