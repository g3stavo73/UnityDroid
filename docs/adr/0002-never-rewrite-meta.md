# ADR 0002: Never rewrite `.meta` files during import

- **Status:** Accepted
- **Date:** 2026-11-28
- **Deciders:** project maintainers
- **Supersedes:** none

## Context

Unity stores asset identity in `.meta` files. A changed GUID silently breaks every
reference pointing at the asset; a dropped field can change import settings; a
renamed folder without its metadata creates duplicate identities.

Importers that "clean up" metadata are a classic source of data loss in Unity
projects, and the damage is invisible until the project is opened in Unity
months later. Users will import projects that already contain corruption, and the
temptation is to repair them during copy.

## Decision

Import is a byte-for-byte copy. Metadata is copied exactly as found, including
line endings and formatting.

- The validator may read metadata and report defects.
- A `.meta` file may be written only when its existing GUID is preserved **and**
  the project index confirms the GUID is unique.
- Repair is an explicit, separate operation with its own confirmation.

## Consequences

### Positive

- Import cannot be the cause of a broken reference, which removes an entire class
  of support questions.
- Hash comparison is a valid test: copy in, copy out, identical.
- A project can be imported, inspected on the phone and moved back to a desktop
  with no risk of change.

### Negative / costs

- Import cannot fix a broken project. Users see errors and must decide what to do.
- Storage overhead while the copy exists in app-private storage.
- Some defects (CRLF/LF drift from a Windows checkout) are reported rather than
  normalised, which may surprise users.

### Follow-up

- M1 exit criterion verifies byte-for-byte equality on the device.
- A future repair action requires its own ADR and its own confirmation flow.

## Alternatives considered

| Alternative | Why rejected |
| --- | --- |
| Normalise metadata during import | Silent identity and setting changes |
| Regenerate missing `.meta` files automatically | A generated GUID has no relationship to references already pointing at the asset; it converts a detectable error into an undetectable one |
| Copy only assets, regenerate all metadata | Destroys every external reference, and discards importer settings |
| Prompt per defect during import | Unusable on a phone for a large project; the report exists for this |

## Notes

See the invariant table in [../02-compatibility-model.md](../02-compatibility-model.md)
(I1–I5) and the import notes in [../01-architecture.md](../01-architecture.md).
