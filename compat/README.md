# Compatibility records

One JSON file per Unity line (`major.minor`), validated by
`compat/schema/record.schema.json` and enforced at read time by
`automation/unitydroid_automation/compat.py`.

The four levels are independent on purpose. Opening a project does not imply it
runs, and running it does not imply its files can be edited:

| Level | Question |
| --- | --- |
| `project_open` | Does the tool read every file, meta file and reference without losing data? |
| `runtime` | Does the project's content execute on the Android player path? |
| `editor` | Can scenes, prefabs, components and settings be modified and saved back? |
| `build` | Can an installable APK be produced on the device? |

Status vocabulary:

| Status | Meaning |
| --- | --- |
| `verified` | A test in this repository passed on this line, and the evidence field names it. |
| `partial` | Some subset works; the notes say which parts do not. |
| `unverified` | The approach is expected to work but nobody tested it. |
| `unsupported` | Investigated and found not workable; notes explain why. |
| `not_attempted` | Out of scope so far. |

Rules:

1. `verified` requires at least one evidence path. The loader downgrades a
   `verified` or `partial` level to `unverified` when the evidence list is empty.
2. A project whose own metadata is broken can never be reported above `partial`
   for `project_open`, `editor` or `build`, whatever the record says.
3. Records describe this project's code, not Unity's capabilities in general. A
   Unity line is not "supported" until the Android player path has been measured
   on hardware, and that has not happened yet (see `docs/00-feasibility.md`).
