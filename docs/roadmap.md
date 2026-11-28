# Roadmap

Each milestone ends with exit criteria that can be checked by a stranger. No
milestone is "done" because the code compiles.

## M0 — Foundation (this commit)

Deliverables: architecture, feasibility analysis, portable runtime core, JNI
bridge, Kotlin app shell, project validator, compatibility records, CI.

Exit criteria:

- `bash scripts/build-native.sh` passes (32 tests) and the PoC driver exits 0.
- `python3 -m pytest` passes (42 tests).
- `gradle :app:assembleDebug` produces an ARM64-only APK.
- The instrumented JNI test passes on one physical device; its result is recorded
  in `docs/` with device and OS build.

## M1 — Project workspace on device

Import through SAF, list projects, open a project view that shows the scan report
on the phone.

Exit criteria:

- Importing a real 2022.3 project preserves every `.meta` file byte-for-byte
  (verified by hash comparison on the device).
- The on-device report matches the host report for the same project, except for
  the root path.
- Opening a 2 000-asset project takes under 5 seconds on the reference device.

## M2 — Real graphics

Dedicated render thread, EGL (GLES3) backend, Vulkan backend, surface loss and
rotation recovery.

Exit criteria:

- A clear-colour frame is presented from the render thread on both backends.
- Rotation and backgrounding cause zero rejected transitions in a 50-cycle
  stress run.
- Frame timing over 10 minutes is recorded with thermals.

## M3 — Runtime boundary

Define the interface a licensed player plugs into (library loading, asset
provider, input, audio, lifecycle). Requires gates G1/G2 from
`docs/00-feasibility.md`.

Exit criteria:

- The interface is documented and covered by a mock player in tests.
- No Unity binary is present in the repository or in build artifacts.
- A user-supplied artifact can be started through the interface *if* G2 allows
  it; otherwise the milestone records the gate as blocking.

## M4 — Editing

Scene view, hierarchy, inspector, console, text asset editing, serialization
round-trips that preserve GUIDs and unknown fields.

Exit criteria:

- Open → save → reopen of a scene produces a byte-identical file, or a diff
  whose changes are all explained.
- Unknown fields survive a round trip (Unity writes fields the editor does not
  understand).
- Blocking edits when the project index reports duplicate or invalid GUIDs.

## M5 — Build

Feasibility-driven. Only what measurement supports; remote build optional and
off by default.

Exit criteria:

- Each build stage is marked `verified`, `unsupported` or `not_attempted` in a
  record, with evidence.
- Any remote path shows the exact payload before sending it.
