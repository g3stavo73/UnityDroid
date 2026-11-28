# ADR 0001: Hybrid layers with hard boundaries

- **Status:** Accepted
- **Date:** 2026-11-28
- **Deciders:** project maintainers
- **Supersedes:** none

## Context

The project needs Android integration (Kotlin), native performance and library
interoperability (C++), Unity's managed ecosystem (C#) and automation (Python).
Allowing every language to call every other language produces code that cannot be
tested without a device, a Unity installation and a Windows desktop at the same
time.

The hardest constraint is testability: the project claims things about metadata
and lifecycle behaviour, so those claims must be checkable on a machine with none
of the target toolchains.

## Decision

Each language owns one layer with one direction of dependency:

| Layer | Language | Calls into |
| --- | --- | --- |
| Application shell | Kotlin | C++ through a small static JNI surface with opaque handles |
| Runtime core | C++17 | Standard library only |
| Managed editor model | C# | Nothing outside the .NET base class library |
| Automation | Python | Files on disk |

The C++ core compiles unchanged for Android and for the host. Kotlin never
implements lifecycle rules; C# never calls JNI; Python never runs as part of
execution.

## Consequences

### Positive

- 32 native tests and a driver run on any machine with a C++17 compiler.
- A lifecycle bug can be reproduced and fixed without a phone.
- Layer ownership is obvious in review: a lifecycle rule in Kotlin is visible as
  a mistake rather than a design choice.

### Negative / costs

- Some logic is duplicated across processes. Unity version parsing exists in
  Python and C# because they serve different tools; each is small and separately
  tested.
- Crossing a boundary takes more code than reaching through it.
- The JNI surface must be kept deliberately small, which sometimes means adding a
  C++ call instead of a Kotlin convenience.

### Follow-up

- Keep `kBridgeApiVersion` in step with JNI changes.
- Revisit only if a layer's responsibilities start to overlap; that would be a new
  ADR.

## Alternatives considered

| Alternative | Why rejected |
| --- | --- |
| Everything in C++ with a thin Kotlin shell | Reimplements Android integration the platform already provides, and loses the JVM tooling for the editor |
| Kotlin plus Java Native Access without JNI | Adds indirection and an unstable boundary; JNI is the supported contract |
| C# as the single language on .NET for Android | Puts lifecycle and editor logic in a runtime Unity does not control, and makes host testing depend on the Android toolchain |
| One process per language with IPC | Large complexity for no benefit at this size |

## Notes

Related: [0002](0002-never-rewrite-meta.md) depends on import being a copy, which
is only enforceable because the file layer is Python and the write path is
explicit.
