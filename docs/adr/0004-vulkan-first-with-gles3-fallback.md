# ADR 0004: Vulkan first, OpenGL ES 3 fallback

- **Status:** Accepted
- **Date:** 2026-11-28
- **Deciders:** project maintainers
- **Supersedes:** none

## Context

Unity's Android player supports both Vulkan and OpenGL ES 3. Vulkan gives better
control over synchronisation and memory, is required for some modern effects and
is advertised by most devices from Android 10 onward.

The problem is that "advertised" is not "working". Some SoC and driver
combinations report Vulkan support and then fail to create a device, present
black frames or crash after a resume. A runtime that silently falls back hides the
one fact the user needs in order to report the problem.

## Decision

Backend selection is explicit and recorded:

1. `Auto` selects Vulkan when the platform advertises Vulkan support at a
   supported API level, otherwise OpenGL ES 3, otherwise no backend.
2. No backend is a failure with a recorded reason, not a silent no-op.
3. A forced preference (`ForceVulkan`, `ForceOpenGLES3`, `NoGraphics`) exists for
   diagnostics and for devices with a known-bad driver.
4. The selected backend and the preference appear in every session report.

A Vulkan failure after selection is reported as a Vulkan failure. It does not
retry with GLES3 inside the same session, because a silent retry would make the
driver problem invisible.

## Consequences

### Positive

- Every bug report states which code path ran.
- Users with a broken Vulkan driver have an escape hatch (forced GLES3) without a
  rebuild.
- Device tests can compare both paths with identical input.

### Negative / costs

- Two backend implementations must be maintained from M2 onward.
- Users of a broken driver see a failure on first launch rather than a
  degraded-but-working frame; the forced preference is discoverable but not
  automatic.
- Automatic retry logic cannot be added later without revisiting this decision.

### Follow-up

- M2 must implement both backends and record frame timing for each.
- Record known-bad device/driver pairs as they are found; do not encode them as
  silent fallbacks.

## Alternatives considered

| Alternative | Why rejected |
| --- | --- |
| GLES3 only | Misses Vulkan-only capabilities and the direction of the platform |
| Vulkan only | Excludes devices where Vulkan is broken but GLES3 works |
| Try Vulkan, fall back silently | Hides the driver defect that the user needs to report, and doubles the failure surface of every test |
| Ask the user at first launch | A technical question most users cannot answer; a default plus a documented override is kinder |

## Notes

Selection logic: `native/src/renderer.cpp`, tested in
`native/tests/test_renderer.cpp`. The engine of record is the session report
field `backend`.
