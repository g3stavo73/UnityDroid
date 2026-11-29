# ADR 0003: Evidence-based compatibility records

- **Status:** Accepted
- **Date:** 2026-11-28
- **Deciders:** project maintainers
- **Supersedes:** none

## Context

Projects of this kind tend to publish a support matrix that nobody can reproduce,
and to conflate "the project opens" with "the project runs". Both behaviours are
easy to produce and hard to reverse once users rely on them.

The four compatibility levels — open, run, edit, build — also fail for different
reasons and at different layers, so a single support label cannot be honest.

## Decision

Compatibility claims live in exactly one place: `compat/records/*.json`, one file
per Unity line, with a status and an evidence list per level.

Rules enforced by the loader and the assessment:

1. Malformed records are rejected.
2. `verified` or `partial` without evidence is downgraded to `unverified`.
3. A project with metadata errors is capped at `partial` for `project_open`,
   `editor` and `build`.
4. An unrecorded Unity line reports `unknown` for every level.
5. Levels are independent; a passing level never implies another.

## Consequences

### Positive

- "Supported" has a definition a reviewer can check.
- Adding a Unity line becomes a test-first activity.
- Marketing language has no route into the repository.
- The record doubles as a release checklist.

### Negative / costs

- Records must be maintained per line, which is manual work.
- The vocabulary has no way to express "probably works", which is intentional but
  sometimes frustrating.
- Evidence is a path, not a signed artefact; a reviewer must confirm that the
  test actually covers the claim.

### Follow-up

- Review the schema when the first `runtime` claim is attempted.
- Add a record for each new Unity line before scanning its projects.

## Alternatives considered

| Alternative | Why rejected |
| --- | --- |
| A single README support table | Unverifiable, and drifts from the code immediately |
| Test names as the only signal | Not machine-readable, and no place for limits or notes |
| Boolean "supported" flag | Cannot express partial support or per-level differences |
| Database or service | Infrastructure the project does not need; JSON in the repository is reviewable in a diff |

## Notes

Schema: [`../../compat/schema/record.schema.json`](../../compat/schema/record.schema.json).
Enforcement: `automation/unitydroid_automation/compat.py`, covered by
`automation/tests/test_compat.py`.
