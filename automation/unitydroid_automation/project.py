"""Structural validation of a Unity project.

The checks here answer one question: after this project passes through UnityDroid,
will Unity still resolve every reference? That is why the GUID index and the
``.meta`` files are treated as the primary contract. Everything else in the
report is secondary.
"""

from __future__ import annotations

import json
import os
import re
from collections.abc import Iterator
from dataclasses import dataclass, field
from pathlib import Path, PurePosixPath

from unitydroid_automation.scene import SceneError, parse_scene
from unitydroid_automation.unity_version import (
    UnityVersion,
    VersionParseError,
    parse_project_version,
)

GUID_RE = re.compile(r"^[0-9a-f]{32}$")
_REFERENCE_RE = re.compile(r"\bguid:\s*([0-9a-fA-F]{32})\b")
_GUID_LINE_RE = re.compile(r"^guid:\s*(?P<guid>\S+)\s*$", re.MULTILINE)
_IMPORTER_RE = re.compile(r"^(?P<importer>[A-Za-z]+Importer):\s*$", re.MULTILINE)

# Unity uses GUIDs that start with sixteen zeroes for built-in resources. They
# never exist inside Assets/, so a reference to one is not a broken reference.
BUILTIN_GUID_PREFIX = "0000000000000000"

GENERATED_DIRECTORIES = {
    "Library",
    "Temp",
    "Logs",
    "Obj",
    "obj",
    "UserSettings",
    "build",
    "Builds",
}

TEXT_REFERENCE_SUFFIXES = {
    ".unity",
    ".prefab",
    ".asset",
    ".mat",
    ".controller",
    ".overrideController",
    ".anim",
    ".mask",
    ".playable",
    ".physicMaterial",
    ".renderTexture",
    ".lighting",
    ".mixer",
    ".signal",
    ".spriteatlas",
    ".shadervariants",
    ".terrainlayer",
    ".guiskin",
    ".fontsettings",
}

SCENE_SUFFIXES = {".unity", ".prefab"}
MAX_SCANNED_FILE_BYTES = 4 * 1024 * 1024
MAX_PARSED_SCENES = 200
# Unity's file id for the script object inside a MonoBehaviour reference.
SCRIPT_REFERENCE_FILE_ID = 11500000

SCENE_ISSUE_CODES = {
    "dangling_reference": ("scene_dangling_reference", "warning"),
    "duplicate_file_id": ("scene_duplicate_file_id", "warning"),
    "dangling_father": ("scene_dangling_father", "warning"),
    "untyped_document": ("scene_untyped_document", "info"),
    "orphan_transform": ("scene_orphan_transform", "info"),
    "content_outside_document": ("scene_content_outside_document", "info"),
}
MAX_REPORTED_REFERENCES = 50

SEVERITY_RANK = {"error": 0, "warning": 1, "info": 2}


class ScanError(RuntimeError):
    """Raised when a directory cannot be scanned at all."""


@dataclass(frozen=True)
class Issue:
    code: str
    severity: str
    path: str
    message: str

    def as_dict(self) -> dict[str, str]:
        return {
            "code": self.code,
            "severity": self.severity,
            "path": self.path,
            "message": self.message,
        }


@dataclass(frozen=True)
class AssetMeta:
    path: str
    guid: str | None
    importer: str | None


@dataclass
class ProjectScan:
    root: Path
    unity_version: UnityVersion | None = None
    revision_hash: str | None = None
    asset_files: int = 0
    asset_folders: int = 0
    meta_files: int = 0
    references_checked: int = 0
    package_dependencies: dict[str, str] = field(default_factory=dict)
    guid_index: dict[str, list[str]] = field(default_factory=dict)
    issues: list[Issue] = field(default_factory=list)

    @property
    def errors(self) -> list[Issue]:
        return [issue for issue in self.issues if issue.severity == "error"]

    @property
    def warnings(self) -> list[Issue]:
        return [issue for issue in self.issues if issue.severity == "warning"]

    @property
    def is_reference_safe(self) -> bool:
        """True when nothing in the project would break an asset reference."""
        return not any(
            issue.code in {"missing_meta", "duplicate_guid", "invalid_guid", "unreadable_meta"}
            for issue in self.issues
        )

    def counts_by_code(self) -> dict[str, int]:
        counts: dict[str, int] = {}
        for issue in self.issues:
            counts[issue.code] = counts.get(issue.code, 0) + 1
        return dict(sorted(counts.items()))

    def as_dict(self) -> dict[str, object]:
        version = str(self.unity_version) if self.unity_version else None
        return {
            "root": str(self.root),
            "unity_version": version,
            "unity_line": self.unity_version.line if self.unity_version else None,
            "revision_hash": self.revision_hash,
            "counts": {
                "asset_files": self.asset_files,
                "asset_folders": self.asset_folders,
                "meta_files": self.meta_files,
                "references_checked": self.references_checked,
                "errors": len(self.errors),
                "warnings": len(self.warnings),
                "issue_codes": self.counts_by_code(),
            },
            "reference_safe": self.is_reference_safe,
            "package_dependencies": dict(sorted(self.package_dependencies.items())),
            "issues": [issue.as_dict() for issue in self.issues],
        }


def _relative(root: Path, path: Path) -> str:
    return PurePosixPath(path.relative_to(root)).as_posix()


def _is_ignored(name: str) -> bool:
    """Unity ignores hidden entries, names ending in '~' and the cvs folder."""
    return (
        name.startswith(".")
        or name.endswith("~")
        or name in {"cvs", "CVS"}
        or name in GENERATED_DIRECTORIES
    )


def _walk_assets(assets: Path) -> Iterator[tuple[Path, bool]]:
    for current, directories, files in os.walk(assets):
        directories[:] = sorted(name for name in directories if not _is_ignored(name))
        for name in sorted(files):
            # A .meta file describes another entry; it is never an asset itself.
            if _is_ignored(name) or name.endswith(".meta"):
                continue
            yield Path(current) / name, False
        for name in directories:
            yield Path(current) / name, True


def _parse_meta(path: Path) -> AssetMeta:
    try:
        with path.open("r", encoding="utf-8", errors="replace") as handle:
            head = handle.read(8192)
    except OSError as error:
        raise ScanError(f"cannot read {path}: {error}") from error
    guid_match = _GUID_LINE_RE.search(head)
    importer_match = _IMPORTER_RE.search(head)
    return AssetMeta(
        path=path.as_posix(),
        guid=guid_match.group("guid") if guid_match else None,
        importer=importer_match.group("importer") if importer_match else None,
    )


def _read_manifest(packages: Path, scan: ProjectScan, root: Path) -> None:
    manifest = packages / "manifest.json"
    if not manifest.is_file():
        return
    try:
        # utf-8-sig: an editor that writes a BOM must not make the manifest
        # unreadable, and a BOM is legal in a JSON text file.
        data = json.loads(manifest.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as error:
        scan.issues.append(
            Issue(
                code="invalid_manifest",
                severity="warning",
                path=_relative(root, manifest),
                message=f"Packages/manifest.json cannot be parsed: {error}",
            )
        )
        return
    dependencies = data.get("dependencies") if isinstance(data, dict) else None
    if isinstance(dependencies, dict):
        for name, version in sorted(dependencies.items()):
            scan.package_dependencies[str(name)] = str(version)


def _collect_references(
    path: Path, scan: ProjectScan, root: Path, guid_index: dict[str, list[str]]
) -> None:
    try:
        if path.stat().st_size > MAX_SCANNED_FILE_BYTES:
            scan.issues.append(
                Issue(
                    code="reference_scan_skipped",
                    severity="info",
                    path=_relative(root, path),
                    message=f"file is larger than {MAX_SCANNED_FILE_BYTES} bytes",
                )
            )
            return
        text = path.read_text(encoding="utf-8", errors="ignore")
    except OSError as error:
        scan.issues.append(
            Issue(
                code="unreadable_file",
                severity="warning",
                path=_relative(root, path),
                message=str(error),
            )
        )
        return

    unresolved: list[str] = []
    for match in _REFERENCE_RE.finditer(text):
        guid = match.group(1).lower()
        scan.references_checked += 1
        if guid.startswith(BUILTIN_GUID_PREFIX) or guid in guid_index:
            continue
        if guid not in unresolved:
            unresolved.append(guid)
    for guid in unresolved[:MAX_REPORTED_REFERENCES]:
        scan.issues.append(
            Issue(
                code="unresolved_reference",
                severity="warning",
                path=_relative(root, path),
                message=(
                    f"guid {guid} is not defined under Assets; it may belong to a package "
                    "or to a project that was copied without its .meta files"
                ),
            )
        )
    if len(unresolved) > MAX_REPORTED_REFERENCES:
        scan.issues.append(
            Issue(
                code="unresolved_reference_truncated",
                severity="info",
                path=_relative(root, path),
                message=f"{len(unresolved) - MAX_REPORTED_REFERENCES} more unresolved guids",
            )
        )


def _scan_scenes(root: Path, scan: ProjectScan, entries: list[tuple[Path, bool]]) -> None:
    """Reads every scene and prefab and checks the references they leave behind.

    Scene references are parsed here and not by the regular-expression pass:
    only a structured read knows that `{fileID: 11500000, guid: ...}` points at
    a script rather than at an object in the same file.
    """
    scenes = sorted(
        path
        for path, is_directory in entries
        if not is_directory and path.suffix in SCENE_SUFFIXES
    )

    for index, path in enumerate(scenes):
        if index >= MAX_PARSED_SCENES:
            scan.issues.append(
                Issue(
                    "scene_scan_truncated",
                    "info",
                    _relative(root, path),
                    f"only the first {MAX_PARSED_SCENES} scenes were inspected",
                )
            )
            break
        relative = _relative(root, path)
        try:
            if path.stat().st_size > MAX_SCANNED_FILE_BYTES:
                scan.issues.append(
                    Issue(
                        "scene_scan_skipped",
                        "info",
                        relative,
                        f"larger than {MAX_SCANNED_FILE_BYTES} bytes",
                    )
                )
                continue
            report = parse_scene(path)
        except (OSError, SceneError) as error:
            scan.issues.append(Issue("scene_unreadable", "warning", relative, str(error)))
            continue

        for problem in report.issues:
            code, severity = SCENE_ISSUE_CODES.get(
                problem.code, (f"scene_{problem.code}", "info")
            )
            scan.issues.append(Issue(code, severity, relative, problem.detail))

        unresolved: list[str] = []
        for scene_object in report.objects:
            for reference in scene_object.external_references:
                scan.references_checked += 1
                if reference.guid.startswith(BUILTIN_GUID_PREFIX):
                    continue
                owners = scan.guid_index.get(reference.guid)
                if not owners:
                    if reference.guid not in unresolved:
                        unresolved.append(reference.guid)
                    continue
                # The index stores meta paths; the asset itself is the meta
                # owner without its sidecar suffix.
                owner = owners[0][: -len(".meta")] if owners[0].endswith(".meta") else owners[0]
                if reference.file_id == SCRIPT_REFERENCE_FILE_ID and not owner.endswith(".cs"):
                    scan.issues.append(
                        Issue(
                            "scene_reference_wrong_type",
                            "warning",
                            relative,
                            f"a script reference resolves to {owner}, which is not C# source",
                        )
                    )

        # Same code as the text pass: one meaning, one identifier. The message
        # adds the object context that only a structured read can provide.
        for guid in unresolved[:MAX_REPORTED_REFERENCES]:
            scan.issues.append(
                Issue(
                    "unresolved_reference",
                    "warning",
                    relative,
                    f"guid {guid} is referenced by an object in this file but not defined "
                    "under Assets; it may belong to a package or to a project copied "
                    "without its .meta files",
                )
            )
        if len(unresolved) > MAX_REPORTED_REFERENCES:
            scan.issues.append(
                Issue(
                    "unresolved_reference_truncated",
                    "info",
                    relative,
                    f"{len(unresolved) - MAX_REPORTED_REFERENCES} more unresolved guids",
                )
            )


def scan_project(root: Path | str) -> ProjectScan:
    root = Path(root).expanduser().resolve()
    if not root.is_dir():
        raise ScanError(f"not a directory: {root}")

    scan = ProjectScan(root=root)
    assets = root / "Assets"
    settings = root / "ProjectSettings"

    if not assets.is_dir():
        scan.issues.append(
            Issue("missing_assets_directory", "error", "Assets", "Assets/ does not exist")
        )
    if not settings.is_dir():
        scan.issues.append(
            Issue(
                "missing_project_settings",
                "error",
                "ProjectSettings",
                "ProjectSettings/ does not exist",
            )
        )

    version_file = settings / "ProjectVersion.txt"
    if version_file.is_file():
        try:
            parsed = parse_project_version(
                version_file.read_text(encoding="utf-8-sig", errors="replace")
            )
            scan.unity_version = parsed.editor_version
            scan.revision_hash = parsed.revision_hash
        except (OSError, VersionParseError) as error:
            scan.issues.append(
                Issue(
                    "invalid_project_version",
                    "error",
                    "ProjectSettings/ProjectVersion.txt",
                    str(error),
                )
            )
    else:
        scan.issues.append(
            Issue(
                "missing_project_version",
                "error",
                "ProjectSettings/ProjectVersion.txt",
                "the file that records the editor version is missing",
            )
        )

    if not (settings / "ProjectSettings.asset").is_file():
        scan.issues.append(
            Issue(
                "missing_project_settings_asset",
                "warning",
                "ProjectSettings/ProjectSettings.asset",
                "the main settings file is missing; the project may have been edited by hand",
            )
        )

    _read_manifest(root / "Packages", scan, root)

    if assets.is_dir():
        entries = list(_walk_assets(assets))
        metas_on_disk = {
            _relative(root, path)
            for path in assets.rglob("*.meta")
            if path.is_file()
            and not any(_is_ignored(part) for part in path.relative_to(assets).parts)
        }
        expected_meta: set[str] = set()

        for path, is_directory in entries:
            if is_directory:
                scan.asset_folders += 1
            else:
                scan.asset_files += 1
            meta_relative = _relative(root, path) + ".meta"
            expected_meta.add(meta_relative)
            if meta_relative not in metas_on_disk:
                scan.issues.append(
                    Issue(
                        "missing_meta",
                        "error",
                        _relative(root, path),
                        "asset has no .meta file; Unity will assign a new GUID and break "
                        "references",
                    )
                )

        for meta_relative in sorted(metas_on_disk - expected_meta):
            scan.issues.append(
                Issue(
                    "orphan_meta",
                    "warning",
                    meta_relative,
                    "meta file has no matching asset",
                )
            )

        for meta_relative in sorted(metas_on_disk):
            scan.meta_files += 1
            try:
                meta = _parse_meta(root / meta_relative)
            except ScanError as error:
                scan.issues.append(Issue("unreadable_meta", "error", meta_relative, str(error)))
                continue
            if meta.guid is None:
                scan.issues.append(
                    Issue("missing_guid", "error", meta_relative, "meta file has no guid field")
                )
                continue
            if not GUID_RE.match(meta.guid):
                scan.issues.append(
                    Issue(
                        "invalid_guid",
                        "error",
                        meta_relative,
                        f"{meta.guid!r} is not a 32-character lowercase hex GUID",
                    )
                )
                continue
            scan.guid_index.setdefault(meta.guid, []).append(meta_relative)

        for guid, paths in sorted(scan.guid_index.items()):
            if len(paths) > 1:
                scan.issues.append(
                    Issue(
                        "duplicate_guid",
                        "error",
                        paths[0],
                        f"guid {guid} is also used by {', '.join(paths[1:])}",
                    )
                )

        for path, is_directory in entries:
            if is_directory or path.suffix not in TEXT_REFERENCE_SUFFIXES:
                continue
            # Scenes and prefabs are read by _scan_scenes, which attributes each
            # reference to an object. Scanning them here as flat text would
            # report the same guid twice with less information.
            if path.suffix in SCENE_SUFFIXES:
                continue
            _collect_references(path, scan, root, scan.guid_index)

        _scan_scenes(root, scan, entries)

    scan.issues.sort(
        key=lambda issue: (SEVERITY_RANK.get(issue.severity, 9), issue.path, issue.code)
    )
    return scan
