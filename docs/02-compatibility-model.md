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

The scanner reads text assets that can contain references (`.unity`, `.prefab`,
`.asset`, `.mat`, controllers, animation, atlases and similar) and extracts
`guid: <32 hex>` pairs, which is how Unity YAML records them.

```text
for each reference guid g in a text asset:
    if g starts with 0000000000000000      -> built-in, ignore
    else if g exists in the GUID index     -> resolved
    else                                   -> unresolved_reference (warning)
```

The index is built from every `.meta` file under `Assets/`, so a reference to a
package asset is reported as unresolved. That is a deliberate limitation: resolving
it needs the package cache, which is an M4 concern.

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
