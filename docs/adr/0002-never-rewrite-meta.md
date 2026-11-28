# 2. Never rewrite `.meta` files during import

Status: accepted

## Context

Unity stores asset identity in `.meta` files. A changed GUID silently breaks
every reference pointing at the asset; a dropped field can change import
settings. Importers that "normalize" metadata are a classic source of data loss.

## Decision

Import is a byte-for-byte copy. The validator may read metadata, and the editor
may write a `.meta` file only when it preserves the existing GUID and only after
the project index confirms the GUID is unique.

## Consequences

- Import cannot fix a broken project. It reports the defects instead, and a
  repair action must be explicit.
- Tests compare hashes, not parsed values, for import.
- Metadata rewriting for new assets is a separate, reviewed operation.
