# Glossary

Terms used across this repository. Where a term is defined by an external system
(Android, Unity), the entry says so, because our meaning may be narrower.

| Term | Meaning in this project |
| --- | --- |
| **ADR** | Architecture Decision Record. A short document recording a decision, its context and the alternatives that were rejected. Indexed in [`adr/README.md`](adr/README.md). |
| **Asset** | A file or folder under `Assets/` in a Unity project, together with its `.meta` sibling. |
| **Assessment** | The per-level result produced by `assess()`, derived from a project scan plus a compatibility record. It can be lower than the record. |
| **Backend** | A graphics implementation selected for a session: `vulkan`, `opengl_es3` or `none`. |
| **Bridge API version** | Integer (`kBridgeApiVersion`, currently `1`) identifying the JNI contract between Kotlin and C++. It is bumped when a call's signature or meaning changes. |
| **Compatibility level** | One of `project_open`, `runtime`, `editor`, `build`. Each is an independent claim, never inferred from another. |
| **Compatibility record** | A JSON file in `compat/records/` describing what has been proven for one Unity line, including evidence paths. |
| **Editor overlay** | The editor's own visual layer: grid, safe area, selection rectangle and handles. Rendered separately from any game output. |
| **GUID** | The 32-character lowercase hexadecimal identifier Unity stores in a `.meta` file to link references to assets. It is not a UUID with dashes. |
| **Host build** | The same C++ core compiled by a normal desktop compiler (`scripts/build-native.sh`), producing the proof-of-concept driver and the unit tests. |
| **Line (Unity line)** | A Unity `major.minor` series such as `2022.3`. Compatibility records are scoped per line. |
| **Meta file** | The `.meta` file beside every asset and folder. It carries the GUID and importer settings. This project never rewrites it during import. |
| **PoC** | Proof of concept: `unitydroid-poc`, the host driver that walks the full lifecycle and writes a session report. |
| **Reference-safe** | A project whose metadata contains no error that would break a reference (no missing, duplicate, malformed or unreadable GUID). |
| **Runtime container** | Everything this project owns around a running project: lifecycle, surface, input routing, backend selection, frame accounting. It is not a game engine. |
| **Scan** | The structural validation of a project directory produced by `scan_project()`. |
| **Session** | One `RuntimeSession`: a lifecycle machine plus backend and frame state. Created when the Android activity starts, destroyed when it ends. |
| **Status vocabulary** | `verified`, `partial`, `unverified`, `unsupported`, `not_attempted` (records), plus the derived `unknown` (assessment). See [`compat/README.md`](../compat/README.md). |
| **Surface** | The Android window buffer (`Surface`/`SurfaceHolder`) that the runtime draws into. Losing it does not destroy the session. |
