# Compatibility model

"Compatible" is four separate claims. Collapsing them into one is how projects
end up claiming support they cannot demonstrate.

| Level | Claim | Falsified by |
| --- | --- | --- |
| `project_open` | Every file, meta file and reference is read without loss | One missing `.meta`, one duplicate GUID, one unreadable file |
| `runtime` | The project's content executes on a device | No player path, a rejected lifecycle transition, a crash on start |
| `editor` | Scenes/prefabs/components can be modified and saved back | A save that changes a GUID, drops a field, or reorders something Unity rejects |
| `build` | An installable APK is produced | Any missing toolchain stage |

A project can be `project_open = verified` and `runtime = not_attempted` at the
same time. That is the normal state of this repository today.

## What must not change

These are the invariants the tooling exists to protect. They come from how Unity
resolves references, not from a preference.

1. **Every asset and folder under `Assets/` has a sibling `.meta` file.**
   Unity creates one on import; if it is missing, Unity invents a new GUID and
   every reference to the old GUID becomes null.
2. **A GUID is 32 lowercase hexadecimal characters and belongs to one asset.**
   Duplicates make resolution order-dependent.
3. **A `.meta` file is never rewritten unless its GUID is preserved.** Formatting
   differences are tolerable; GUID changes are not.
4. **Ignored entries stay ignored.** Names starting with `.`, names ending with
   `~`, and `cvs` folders are not imported by Unity and must not be given
   metadata by us.
5. **References that point outside `Assets/` are not automatically errors.**
   Package assets and built-in resources have GUIDs we cannot see. References
   with the built-in prefix `0000000000000000` are excluded; anything else that
   is unresolved is reported as a warning with that exact explanation.

## Scanner codes

| Code | Severity | Meaning |
| --- | --- | --- |
| `missing_meta` | error | Asset without metadata; reference loss ahead |
| `missing_guid` | error | `.meta` file has no `guid` field |
| `invalid_guid` | error | GUID is not 32 lowercase hex characters |
| `duplicate_guid` | error | Two entries claim one GUID |
| `unreadable_meta` | error | File could not be read |
| `orphan_meta` | warning | Metadata without an asset |
| `unresolved_reference` | warning | Scene/prefab references a GUID absent from `Assets/` |
| `unresolved_reference_truncated` | info | Too many unresolved GUIDs, list truncated |
| `missing_project_version` | error | `ProjectSettings/ProjectVersion.txt` absent |
| `invalid_project_version` | error | Version text cannot be parsed |
| `missing_assets_directory` | error | `Assets/` absent |
| `missing_project_settings` | error | `ProjectSettings/` absent |
| `missing_project_settings_asset` | warning | `ProjectSettings.asset` absent |
| `invalid_manifest` | warning | `Packages/manifest.json` cannot be parsed |
| `unreadable_file` | warning | A text asset could not be read |
| `reference_scan_skipped` | info | File larger than the 4 MB scan limit |

The scanner reads text assets of the types that hold references (`.unity`,
`.prefab`, `.asset`, `.mat`, controllers, animation, atlases and similar) and
extracts `guid: <32 hex>` pairs, which is how Unity YAML records references.

Known limits, stated rather than hidden:

- A reference to a package asset is reported as unresolved. Resolving it needs
  the package cache, which is a milestone 3 concern.
- Files above 4 MB are skipped and reported as info; the limit exists so a large
  binary asset cannot stall the scan.
- The scanner reads metadata, not serialized content. It cannot tell whether a
  component's fields are still valid for the target Unity version.

## Version policy

Unity lines are `major.minor` (for example `2022.3`). Patches inside a line rarely
change formats, but player interfaces and managed assemblies do change between
lines. Therefore:

- A record covers one line and lists the exact versions tested.
- A project on an unrecorded line is reported as `unknown`, never as "supported".
- Records are added only with evidence, and the loader rejects malformed records
  (bad schema, unknown status, missing level).

Parsing accepts the real format, including streams:
`2022.3.62f3`, `2021.3.45f2`, `2017.4.40f1`, and pre-release forms such as
`6000.0.0b13`. Ordering ranks stream before revision, so an alpha never sorts
above the final build of the same patch.

## Workflow

```bash
cd automation
python3 -m pytest                                   # validator suite
python3 -m unitydroid_automation scan ../automation/fixtures/sample_project \
        --records ../compat/records \
        --json /tmp/report.json --markdown /tmp/report.md
```

Exit codes: `0` no errors, `1` project errors (or warnings with
`--fail-on-warnings`), `2` the project or records could not be read.

The fixture project is deliberately broken: it seeds a missing `.meta`, an
orphan `.meta`, a duplicate GUID, an invalid GUID, a `.meta` without a GUID and
an unresolved scene reference. It is the reference for what a failing metadata
report looks like; the layout errors in the scanner table are covered by
generated temporary projects in the test suite instead.
A clean project is generated in the test suite so both paths stay covered.
