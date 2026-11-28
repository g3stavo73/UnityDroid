# 1. Hybrid layers with hard boundaries

Status: accepted

## Context

The project needs Android integration (Kotlin), native performance and library
interop (C++), Unity's managed ecosystem (C#), and automation (Python). Letting
all four languages reach into each other produces code that nobody can test.

## Decision

Each language owns one layer and one direction of dependency:

- Kotlin calls C++ through a small static JNI surface with opaque handles.
- C++ core depends only on the standard library.
- C# models editor state; it does not call C++ or Kotlin.
- Python validates and reports; it never runs on the device as part of execution.

## Consequences

- The C++ core builds on any host, which is why 32 tests run without a device.
- Some data structures are duplicated (version parsing exists in Python and C#).
  That is accepted: they serve different processes, and each is small.
- Adding a feature sometimes means crossing a boundary deliberately rather than
  reaching through it, which is slower to write and faster to maintain.
