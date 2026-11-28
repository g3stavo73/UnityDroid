# Compatibility model

"Compatible" is four separate claims. Collapsing them into one is how projects
end up advertising support they cannot demonstrate.

| Level | Claim | Falsified by |
| --- | --- | --- |
| `project_open` | Every file, meta file and reference is read without loss | One missing `.meta`, one duplicate GUID, one unreadable file |
| `runtime` | The project's content executes on a device | No player path, a rejected transition, a crash on start |
| `editor` | Scenes, prefabs, components and settings can be modified and saved back | A save that changes a GUID, drops a field or produces output Unity rejects |
| `build` | An installable APK is produced | Any missing toolchain stage |

A project can be `project_open = verified` while `runtime = not_attempted`. That
is the normal state of this repository today. The four levels are stored and
reported independently, and no level is inferred from another.

## Metadata invariants

These invariants follow from how Unity resolves references, not from preference.
Every check in the validator exists to protect one of them.

| ID | Invariant | Why |
| --- | --- | --- |
| **I1** | Every asset and folder under `Assets/` has a sibling `.meta` file | Without it Unity assigns a new GUID and every existing reference becomes null |
| **I2** | A GUID is 32 lowercase hexadecimal characters and belongs to exactly one asset | Duplicate GUIDs make resolution order-dependent |
| **I3** | A `.meta` file is never rewritten unless its GUID is preserved | Formatting differences are tolerable; identity changes are not |
| **I4** | Ignored entries stay ignored | Names starting with `.`, names ending with `~` and `cvs` folders are not imported by Unity and must not gain metadata |
| **I5** | References outside `Assets/` are not automatically errors | Package and built-in resources have GUIDs the project cannot see |

I5 is why unresolved references are warnings, not errors. The scanner excludes
the built-in prefix `0000000000000000` and reports everything else with an
explanation rather than a verdict.

## Reference resolution

Two readers share the work, and neither reads the same file as the other.

**Scenes and prefabs** (`.unity`, `.prefab`) are read by the structured reader in
`automation/unitydroid_automation/scene.py`. It parses one YAML document per
object and distinguishes three kinds of reference, which a text scan cannot tell
apart:

| Reference shape | Example | Checked as |
| --- | --- | --- |
| Local, no GUID | `m_Father: {fileID: 11}` | Must resolve inside the same file |
| External, GUID | `m_Script: {fileID: 11500000, guid: 9f2b...}` | Must resolve in the GUID index |
| Built-in, zero prefix | `{fileID: 10303, guid: 0000000000000000f000...}` | Ignored, like the text pass |

A reference is local only when it has no GUID. Treating `{fileID: 11500000, guid:
...}` as local would report every script in every scene as a broken object, which
is why the distinction belongs to the parser rather than to a filter afterwards.
Objects marked `stripped` and `PrefabInstance` documents describe objects that
live in the source prefab; their local identifiers belong to that file and are
never checked here.

The structured read adds one rule a text scan cannot express: a reference with
file id `11500000` is a script reference and must resolve to `.cs`, otherwise
`scene_reference_wrong_type` is reported. Materials, textures and prefabs are
checked for existence only.

**Everything else** (`.asset`, `.mat`, controllers, animation, atlases and
similar) is read as text and scanned for `guid: <32 hex>` pairs.

```text
for each reference guid g:
    if g starts with 0000000000000000      -> built-in, ignore
    else if g exists in the GUID index     -> resolved
    else                                   -> unresolved_reference (warning)
```

The index is built from every `.meta` file under `Assets/`, so a reference to a
package asset is reported as unresolved. That is a deliberate limitation: resolving
it needs the package cache, which is an M4 concern.

## Reading is not editing

The reader keeps each object's YAML document intact when asked
(`parse_scene(path, keep_raw=True)`, `inspect-scene --keep-raw`), including
fields it does not understand. That is the prerequisite for a future writer, not
a writer: no code in this repository rewrites a scene or a `.meta` file, and no
round-trip has been proven. Project editing therefore stays unclaimed until a
write path exists and a byte-level round-trip test passes.

## Scanner codes

| Code | Severity | Meaning |
| --- | --- | --- |
| `missing_meta` | error | Asset without metadata; reference loss ahead |
| `missing_guid` | error | `.meta` file has no `guid` field |
| `invalid_guid` | error | GUID is not 32 lowercase hex characters |
| `duplicate_guid` | error | Two entries claim one GUID |
| `unreadable_meta` | error | Metadata file could not be read |
| `missing_project_version` | error | `ProjectSettings/ProjectVersion.txt` is absent |
| `invalid_project_version` | error | Version text cannot be parsed |
| `missing_assets_directory` | error | `Assets/` is absent |
| `missing_project_settings` | error | `ProjectSettings/` is absent |
| `orphan_meta` | warning | Metadata without an asset |
| `unresolved_reference` | warning | A reference points at a GUID absent from `Assets/` |
| `missing_project_settings_asset` | warning | `ProjectSettings.asset` is absent |
| `invalid_manifest` | warning | `Packages/manifest.json` cannot be parsed |
| `unreadable_file` | warning | A text asset could not be read |
| `unresolved_reference_truncated` | info | Too many unresolved GUIDs; list truncated |
| `reference_scan_skipped` | info | File exceeds the 4 MB scan limit |
| `scene_dangling_reference` | warning | A local identifier in a scene points at an object that is not in the file |
| `scene_duplicate_file_id` | warning | One file identifier is used by two objects |
| `scene_dangling_father` | warning | A Transform names a parent that is not a Transform in the file |
| `scene_reference_wrong_type` | warning | A script reference resolves to a file that is not C# source |
| `scene_unreadable` | warning | Binary scene, invalid UTF-8 or unreadable file; not inspected |
| `scene_untyped_document` | info | A YAML document has no object type name |
| `scene_orphan_transform` | info | A Transform has no GameObject in the file |
| `scene_content_outside_document` | info | Text appears before the first document header |
| `scene_scan_skipped` | info | Scene exceeds the 4 MB parse limit |
| `scene_scan_truncated` | info | Only the first 200 scenes were inspected |

Issues are sorted by severity, then path, then code, so two runs on the same tree
produce identical output.

## Assessment rules

A record states what has been proven for a Unity line. An assessment states what
can be said about one project on that line. The assessment is deterministic:

1. If the project declares no version, every level is `unknown`.
2. If no record matches the `major.minor` line, every level is `unknown`, with a
   note listing the recorded lines.
3. Otherwise each level starts from the record, except that a `verified` or
   `partial` claim with an empty evidence list is downgraded to `unverified`.
4. If the project has any error, `project_open`, `editor` and `build` are capped
   at `partial`, and the blocking codes are listed.
5. If the project is not reference-safe, `runtime` is reported as `unverified`,
   because a build from broken references cannot be trusted.

Assessment never upgrades a level. Records cannot hide a defect in a project, and
a project cannot inherit a claim it has not earned.

## Version policy

Unity lines are `major.minor`, for example `2022.3`. Patches within a line rarely
change formats, but player interfaces and managed assemblies change between
lines. Therefore:

- A record covers one line and lists the exact versions tested.
- A project on an unrecorded line is `unknown`, never "supported".
- Records are added only with evidence, and malformed records are rejected at
  load time (bad schema, unknown status, missing level).

Parsing accepts the real format, including pre-release streams:
`2022.3.62f3`, `2021.3.45f2`, `2017.4.40f1`, `6000.0.0b13`. Ordering ranks the
stream before the revision, so an alpha never sorts above the final build of the
same patch. Identical logic exists in Python and C# because the two run in
different processes; both are unit tested.

## Workflow

```bash
cd automation
python3 -m pytest

python3 -m unitydroid_automation scan ../automation/fixtures/sample_project \
    --records ../compat/records \
    --json /tmp/report.json \
    --markdown /tmp/report.md
```

| Exit code | Meaning |
| --- | --- |
| `0` | No errors (warnings allowed unless `--fail-on-warnings`) |
| `1` | The project has errors |
| `2` | The project or the records could not be read |

The fixture project seeds a missing `.meta`, an orphan `.meta`, a duplicate GUID,
an invalid GUID, a `.meta` without a GUID and an unresolved scene reference. It is
the reference for what a failing metadata report looks like. Layout failures
(missing `Assets/`, wrong version file) are covered by temporary projects generated
in the test suite.

## Known limits

- The scanner reads metadata, not serialised content. It cannot tell whether a
  component's fields are valid for the target Unity version.
- Files above 4 MB are skipped and reported as info, so a large binary asset
  cannot stall a scan.
- Package-owned GUIDs are not resolvable from `Assets/`; they appear as warnings
  by design (I5).
- The reporter has no concept of a partial project: it describes the whole tree.

Evidence requirements and the status vocabulary are defined in
[`../compat/README.md`](../compat/README.md).
