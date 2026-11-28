# Architecture

## Goals this layout serves

1. Run on Android ARM64 natively, without emulating a desktop.
2. Keep project files compatible with Unity: the same folder layout, the same
   `.meta` files, the same GUIDs.
3. Keep the runtime and the editor separable, so a bug in the editor cannot stop
   a game from running and vice versa.
4. Make every claim testable on a machine that has no Unity installation.

## Layers

| Layer | Language | Owns | Must not do |
| --- | --- | --- | --- |
| Application shell | Kotlin | Activity lifecycle, surfaces, input, permissions, Storage Access Framework, notifications, foreground/background policy | Parse Unity files, own frame timing decisions of the native core |
| Runtime core | C++17 (portable) | Lifecycle state machine, backend selection, frame accounting, editor overlay geometry, session report | Call Android APIs directly, assume a GPU exists |
| Platform bridge | C++ (`native/jni`) + JNI | Handle table, string conversion, null safety | Contain logic that the host tests cannot reach |
| Graphics backends | C++ on Vulkan / OpenGL ES 3 | Swapchain/surface creation, context loss handling | Render the editor's own UI (that is Kotlin/Android views for now) |
| Managed editor model | C# (.NET 8) | Unity version parsing, `.meta` model, project index | Write files before the index confirms GUID uniqueness |
| Automation | Python 3.11+ | Project validation, GUID integrity, compatibility reports, CI gates | Run on the device as part of normal execution |

The C++ core is compiled twice: once by the NDK into `libunitydroid.so`, and once
by any host C++17 compiler into `unitydroid-poc` plus the unit tests. That is the
mechanism that lets CI verify lifecycle and overlay behaviour without a device.

```
┌──────────────────────────────────────────────────────────────┐
│ Kotlin: UnityDroidActivity, RuntimeSurfaceView, WorkspaceStore│
│         GraphicsProbe, RuntimeSession (thin)                  │
└───────────────┬──────────────────────────────────────────────┘
                │ JNI (static functions, opaque jlong handle)
┌───────────────▼──────────────────────────────────────────────┐
│ C++: unitydroid::RuntimeSession                              │
│  ├─ LifecycleMachine   (state + legal transitions)            │
│  ├─ SelectBackend      (Vulkan → GLES3 → None)                │
│  ├─ FrameStats         (frames, inactive ticks, frame time)   │
│  └─ OverlaySurface     (grid, safe area, selection handles)    │
└───────────────┬──────────────────────────────────────────────┘
                │ same code, host build
┌───────────────▼──────────────────────────────────────────────┐
│ unitydroid-poc (driver)  +  unitydroid-tests (32 tests)        │
└──────────────────────────────────────────────────────────────┘
```

## Lifecycle contract

The runtime mirrors the Android activity and surface callbacks. Every transition
is recorded with its timestamp, the event, the resulting state and whether it was
accepted. Rejections are data, not exceptions: Android delivers callbacks in
orders that look wrong on paper but are normal in practice (for example
`onResume` before the surface exists).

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

Rules that follow from this table:

- A frame can only advance while the state is `running`. Ticks received while
  suspended or stopped are counted in `ticks_while_inactive` instead of being
  silently dropped, so a misbehaving frame driver is visible in the report.
- `Stop` is terminal. Re-initialising requires a new session, which matches an
  activity being recreated.
- `SurfaceLost` keeps the runtime alive but returns it to `configured`; the
  session survives the surface, so a rotation does not reload project data.

## Threading

| Work | Thread | Reason |
| --- | --- | --- |
| Activity and surface callbacks | Main | Required by the platform |
| Native session calls | Main (current PoC) | The core is cheap and lock-free; keeping one thread removes a whole class of races while the contract is being proven |
| Project import | `Dispatchers.IO` | Blocking file copies must not stall the frame loop |
| Future game render loop | Dedicated render thread | Milestone 2: the game surface needs its own thread and EGL/Vulkan context; the state machine already models the handoff |

The native core has no global state and no internal locks. Each `RuntimeSession`
is single-threaded by contract; if the render thread is introduced, calls are
marshalled onto it rather than making the core thread-safe.

## Graphics split

Two consumers, two requirements:

- **Game surface.** Vulkan first, OpenGL ES 3 fallback. The selected backend is
  recorded in every report (`backend`), because "Vulkan advertised" and "Vulkan
  usable" are different facts and device drivers disagree.
- **Editor overlay.** Grid, safe area, selection rectangle and handles. During
  the PoC this is rendered by `OverlaySurface` on the CPU into an RGBA buffer.
  That is not a placeholder: it gives a deterministic checksum that CI and
  instrumented tests compare, which is how overlay regressions are caught
  without screenshot services.

`OverlayProjection` maps overlay pixel space (origin top-left) to clip space, and
`Orthographic` provides the same for world-space editing. Both are unit tested
against their corners.

## Storage and permissions

- No storage permission is declared. The user picks one tree through
  `ACTION_OPEN_DOCUMENT_TREE`, and the app asks for a persistable read grant.
- A project is copied byte-for-byte into app-private storage. `.meta` files are
  copied untouched: rewriting them is the fastest way to break GUID references.
- Root is never required and never used. A project outside the granted tree is
  simply not visible.
- Import reports whether `Assets/` and `ProjectSettings/ProjectVersion.txt` were
  found, because a folder that lacks them is not a Unity project and the user
  deserves to know immediately.

## Language boundaries and why they are sharp

- Kotlin never owns lifecycle rules. It forwards `onCreate`/`onResume`/surface
  callbacks; the rules live in C++ where they are unit tested on the host.
- C++ never calls Android APIs outside the JNI file and the future backend
  implementations. The portable core only includes standard headers, so it can
  be tested anywhere.
- C# never duplicates the Python validators. It models what the editor needs in
  memory (index, meta, version). Compatibility policy and report generation stay
  in Python, which is where CI runs them.
- Python is not a runtime dependency. `docs/04-build-system.md` explains where
  that line may need to move for on-device builds, and why moving it is a
  deliberate decision rather than drift.

## What this architecture deliberately does not include yet

- A scene loader or serializer. Reading Unity YAML into editable objects is a
  milestone 3 concern and the format is versioned per Unity release.
- A Vulkan or EGL implementation. The backend enum, selection policy, failure
  paths and tests exist; the actual device swapchain does not.
- Package resolution (`Packages/manifest.json` is read and reported, not
  resolved).
- A build pipeline. `docs/04-build-system.md` lists the stages and the
  feasibility questions that must be answered before any of them is promised.
