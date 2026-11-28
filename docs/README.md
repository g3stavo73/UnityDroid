# Documentation

| Document | Answers |
| --- | --- |
| [00-feasibility.md](00-feasibility.md) | What can be built, what needs authorization, what is actually verified |
| [01-architecture.md](01-architecture.md) | Which layer owns what, the lifecycle contract, threading, storage |
| [02-compatibility-model.md](02-compatibility-model.md) | The four compatibility levels, GUID invariants, scanner codes |
| [03-reference-portmaster-unity.md](03-reference-portmaster-unity.md) | What the reference project teaches, what must not be copied |
| [04-build-system.md](04-build-system.md) | Every build stage, on-device feasibility, the remote boundary |
| [05-testing.md](05-testing.md) | What runs where, determinism, device rules, known gaps |
| [roadmap.md](roadmap.md) | Milestones with exit criteria |
| [adr/](adr/) | Decisions with their rejected alternatives |

## How claims are written here

Three words are used with fixed meaning:

- **Implemented** — the code exists and a test in this repository runs it.
- **Unverified** — the code or approach exists but nothing has run it on the
  target (device, toolchain, Unity line).
- **Not attempted** — no code, no promise.

If a sentence cannot be mapped to one of those, it does not belong in the
documentation. `compat/records/` applies the same rule mechanically.
