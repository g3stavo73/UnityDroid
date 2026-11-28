# 3. Evidence-based compatibility records

Status: accepted

## Context

Projects like this tend to publish a support matrix that nobody can reproduce.
The four compatibility levels (open, run, edit, build) are also routinely
conflated, which makes "supported" meaningless.

## Decision

`compat/records/*.json` is the only place a compatibility claim lives. Each level
has a status and an evidence list. The loader rejects malformed records and
downgrades `verified`/`partial` to `unverified` when there is no evidence. The
assessment additionally caps a broken project at `partial`.

## Consequences

- Adding a Unity line is a test-first activity.
- The record cannot express "probably works", which is deliberate.
- Marketing-style claims have no path into the repository.
