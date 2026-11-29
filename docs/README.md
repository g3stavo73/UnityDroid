# Documentation

> **Discontinued.** Development stopped and this documentation will no longer be
> updated. It is kept as a record of what was implemented, what was verified and
> what remained blocked. The repository status is explained in
> [`../README.md`](../README.md).

Documentation for UnityDroid, a Unity development environment for Android ARM64.
Start here if you need to understand what the project claims, what it has
actually proven, and what is blocked.

## Reading guide

| If you are… | Read, in order |
| --- | --- |
| Evaluating the project | [Feasibility](00-feasibility.md) → [Compatibility model](02-compatibility-model.md) → [Roadmap](roadmap.md) |
| Contributing code | [Architecture](01-architecture.md) → [Testing](05-testing.md) → [`../AGENTS.md`](../AGENTS.md) |
| Reviewing a compatibility claim | [`../compat/README.md`](../compat/README.md) → [Compatibility model](02-compatibility-model.md) |
| Planning build or runtime work | [Feasibility](00-feasibility.md) → [Build system](04-build-system.md) → [Reference audit](03-reference-portmaster-unity.md) |
| Asking whether Unity can run on Android | [Running Unity on Android](06-unity-on-android.md) |
| Looking for a definition | [Glossary](glossary.md) |

## Document map

| Document | Purpose | Kind |
| --- | --- | --- |
| [00-feasibility.md](00-feasibility.md) | Dependency and licensing assessment, verification status, decision gates, risks | Living analysis |
| [01-architecture.md](01-architecture.md) | Layers, component responsibilities, lifecycle contract, threading, storage | Living design |
| [02-compatibility-model.md](02-compatibility-model.md) | Compatibility levels, metadata invariants, scanner codes, version policy | Specification |
| [03-reference-portmaster-unity.md](03-reference-portmaster-unity.md) | What the reference project teaches and what must not be copied | Audit record |
| [04-build-system.md](04-build-system.md) | Build stages, on-device feasibility, the local/remote boundary | Feasibility study |
| [05-testing.md](05-testing.md) | Test layers, commands, coverage map, device rules, known gaps | Living design |
| [06-unity-on-android.md](06-unity-on-android.md) | The four meanings of "port Unity", root causes, what is implemented | Analysis |
| [glossary.md](glossary.md) | Definitions used consistently across the repository | Reference |
| [roadmap.md](roadmap.md) | Milestones, dependencies and exit criteria | Plan |
| [`../experiments/debian-box64/README.md`](../experiments/debian-box64/README.md) | The Debian ARM64 + Box64 editor experiment, its procedure and its evidence template | Experiment |
| [adr/](adr/README.md) | Decisions, their context and rejected alternatives | Decision records |

## Conventions

### Claim vocabulary

Three words have fixed meaning throughout the documentation and the code:

| Word | Means |
| --- | --- |
| **Implemented** | The code exists and a test in this repository executes it. |
| **Unverified** | The code or approach exists, but nothing has run it on the target (a device, a toolchain, a Unity line). |
| **Not attempted** | No code and no promise. |

A statement that cannot be mapped to one of these does not belong in the docs.
[`compat/README.md`](../compat/README.md) applies the same rule mechanically, so
a claim without evidence is downgraded rather than trusted.

### Style

- British spelling in prose: *licence*, *behaviour*, *colour*, *authorisation*,
  *normalise*, *artefact*. Identifiers and quoted messages keep their original
  spelling (`color`, `Initialize`).
- Headings are sentence case: "Lifecycle contract", not "Lifecycle Contract".
- Tables over prose for enumerations; prose over tables for reasoning.
- File paths are written relative to the repository root, in backticks.
- Cross-references use relative links, so the documentation works offline and in
  a code review diff.
- No screenshots. Anything visual is either a diagram with a textual equivalent
  or a checksum produced by a test.

### Numbers and gates

- Test counts in the documentation are exact at the time of writing and are
  re-checked in review. If you add a test, update the count where it appears.
- Decision gates are `G1`–`G4` ([feasibility](00-feasibility.md)); milestones are
  `M0`–`M5` ([roadmap](roadmap.md)); invariants are `I1`–`I5`
  ([compatibility model](02-compatibility-model.md)). Cite the identifier, not
  the section title.

## Maintenance

| When | Update |
| --- | --- |
| A test is added or removed | Counts in this index, `00-feasibility.md`, `05-testing.md`, `roadmap.md` |
| A milestone closes | `roadmap.md` status and `compat/records/*.json` |
| A Unity line is tested | `compat/records/`, never the roadmap alone |
| An architectural decision is reversed | A new ADR that supersedes the old one; do not edit history |
| A build stage is measured | `04-build-system.md` measurement table plus the relevant record |

Documentation is reviewed with the code in the same pull request. A behavioural
change with no documentation change is treated as incomplete.
