# Compatibility records

One JSON file per Unity line (`major.minor`) stating what has been proven for
that line. This directory is the only place a compatibility claim is allowed to
live.

- Schema: [`schema/record.schema.json`](schema/record.schema.json)
- Enforcement: `automation/unitydroid_automation/compat.py`
- Rationale: [../docs/02-compatibility-model.md](../docs/02-compatibility-model.md)
  and [ADR 3](../docs/adr/0003-evidence-based-compatibility.md)

## Records

| File | Unity line | Tested versions | Highest level |
| --- | --- | --- | --- |
| [`unity-2021.3.json`](records/unity-2021.3.json) | 2021.3 | none | `unverified` (project open only) |
| [`unity-2022.3.json`](records/unity-2022.3.json) | 2022.3 | 2022.3.62f3 (fixture only) | `partial` (project open) |
| [`unity-6000.0.json`](records/unity-6000.0.json) | 6000.0 | none | `unverified` (project open only) |

No line has a `runtime`, `editor` or `build` claim above `not_attempted`. That is
accurate: nothing has been executed, edited or built.

## Levels

| Level | Question |
| --- | --- |
| `project_open` | Does the tool read every file, meta file and reference without losing data? |
| `runtime` | Does the project's content execute on the Android player path? |
| `editor` | Can scenes, prefabs, components and settings be modified and saved back? |
| `build` | Can an installable APK be produced on the device? |

## Status vocabulary

| Status | Meaning | Requires evidence |
| --- | --- | --- |
| `verified` | A test in this repository passed for this line | Yes |
| `partial` | A defined subset works; the notes say what does not | Yes |
| `unverified` | Expected to work, never tested | No |
| `unsupported` | Investigated and found not workable; the notes explain why | No, but notes required |
| `not_attempted` | Out of scope so far | No |

The assessment adds one derived status, `unknown`, used when a project declares
no version or no record matches its line. `unknown` can never be written to a
record.

## Evidence rules

1. A `verified` or `partial` level must name at least one path in `evidence`.
   Without it the loader downgrades the level to `unverified`.
2. Evidence must be reproducible: a test file in the repository, or a measurement
   document with device, OS build and date. "It worked on my phone" is not
   evidence.
3. A project with metadata errors can never be assessed above `partial` for
   `project_open`, `editor` or `build`, regardless of what the record says.
4. Evidence from another platform (for example a Linux port) does not transfer.
   The claim is about this code on Android.
5. A record is never edited to remove a failure. Supersede it with a new record
   or add a note with the new evidence.

## Adding a record

1. Copy the closest existing file and set `unity_line` to the new `major.minor`.
2. Keep every level; use `not_attempted` where nothing has been done.
3. Add the version you actually tested to `tested_versions`.
4. For each level you raise, add the evidence path and a note describing the
   limit of the claim.
5. Run the suite (`cd automation && python3 -m pytest`); `test_repository_records.py`
   loads every shipped record and fails if one is malformed or its evidence is
   missing.
6. Scan a project on that line and check that the assessment reports what you
   expect.
7. Update the table above.

## Review checklist

- [ ] Every `verified` or `partial` level has evidence that exists in the tree.
- [ ] `notes` describes what is *not* covered, not only what is.
- [ ] No level was raised because another level passed.
- [ ] `tested_versions` lists real versions, not a line name.
- [ ] The table above matches the files.
