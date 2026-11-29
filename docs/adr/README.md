# Architecture Decision Records

An ADR records a decision that is expensive to reverse, the context in which it
was made and the alternatives that were rejected. Decisions are not rewritten:
when one changes, a new ADR supersedes it.

Format: [template.md](template.md). Numbering is sequential and permanent.

| ADR | Title | Status | Date |
| --- | --- | --- | --- |
| [0001](0001-hybrid-language-layers.md) | Hybrid layers with hard boundaries | Accepted | 2026-11-28 |
| [0002](0002-never-rewrite-meta.md) | Never rewrite `.meta` files during import | Accepted | 2026-11-28 |
| [0003](0003-evidence-based-compatibility.md) | Evidence-based compatibility records | Accepted | 2026-11-28 |
| [0004](0004-vulkan-first-with-gles3-fallback.md) | Vulkan first, OpenGL ES 3 fallback | Accepted | 2026-11-28 |

## When to write one

Write an ADR when a decision:

- changes a layer boundary or the direction of a dependency;
- adds a permanent data-format rule (for example, how metadata is written);
- commits the project to an external dependency or a licence-sensitive path;
- would be costly to discover later from the diff alone.

Do not write one for naming, formatting or a local refactor. Those belong in the
pull request.
