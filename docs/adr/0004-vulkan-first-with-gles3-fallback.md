# 4. Vulkan first, OpenGL ES 3 fallback

Status: accepted

## Context

Unity's Android player supports both. Vulkan gives better control and is
mandatory-optional on modern devices, but some drivers advertise it and then fail
to create a device.

## Decision

`BackendPreference.Auto` selects Vulkan when the platform advertises support,
otherwise OpenGL ES 3, otherwise reports no backend and fails initialization with
a recorded reason. A forced preference exists for diagnostics and for devices
with a known-bad Vulkan driver.

## Consequences

- Backend choice is recorded in every session report, so a bug report always
  says which path ran.
- A Vulkan failure is a visible failure, not a silent fallback. Silent fallback
  would hide the driver problem that users need to know about.
- Device tests must run both paths.
