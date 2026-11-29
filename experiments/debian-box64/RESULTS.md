# Debian ARM64 + Box64 results

Every row is a measurement, not an expectation. Anything not measured stays
`not attempted`; a partial result is `unverified` until it repeats on the same
device with the same versions.

## Environment

| Field | Value |
| --- | --- |
| Device | not attempted |
| SoC | not attempted |
| RAM | not attempted |
| Android version / SDK | not attempted |
| Kernel | not attempted |
| ABI / ABIs | not attempted |
| Debian suite | not attempted |
| `proot` version | not attempted |
| `box64` version and build flags | not attempted |
| Display path (X11 / Xwayland / VNC) | not attempted |
| Unity Editor version | not attempted |
| Unity licence tier | not attempted |

## Gates

| Gate | Result | Evidence |
| --- | --- | --- |
| Debian ARM64 userspace boots under `proot` | not attempted | — |
| Native ARM64 binary runs inside the userspace | not attempted | — |
| Box64 runs a trivial x86-64 binary | not attempted | — |
| Editor dependencies resolved (`ldd` clean) | not attempted | — |
| Display server accepts a window | not attempted | — |
| Editor process starts | not attempted | — |
| Editor reaches its licence check | not attempted | — |
| Editor opens a project | not attempted | — |
| Scene View renders a frame | not attempted | — |
| GPU is hardware-accelerated (not llvmpipe) | not attempted | — |

## Measurements

| Metric | Value |
| --- | --- |
| Time to Editor window | not attempted |
| Time to project open | not attempted |
| Idle RSS | not attempted |
| RSS with a project open | not attempted |
| Frame time in the Scene View | not attempted |
| Thermal throttling observed | not attempted |

## Blockers

| # | Blocker | Root cause | Investigated alternative |
| --- | --- | --- | --- |
| — | none recorded yet | — | — |
