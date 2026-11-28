"""Unity version compatibility records and per-project assessment.

A record may only claim a level after a test produced evidence for it. The
assessment never upgrades a project above what its own files prove: a project
with broken metadata stays "partial" for editing even if the version line is
otherwise verified.
"""

from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path

from unitydroid_automation.project import ProjectScan
from unitydroid_automation.unity_version import UnityVersion

ASSESSMENT_LEVELS = ("project_open", "runtime", "editor", "build")
RECORD_STATUSES = ("verified", "partial", "unverified", "unsupported", "not_attempted")
STATUS_RANK = {
    "unknown": 0,
    "not_attempted": 1,
    "unsupported": 1,
    "unverified": 2,
    "partial": 3,
    "verified": 4,
}


class RecordError(ValueError):
    """Raised when a compatibility record is malformed."""


@dataclass(frozen=True)
class LevelRecord:
    status: str
    evidence: tuple[str, ...] = ()
    notes: str = ""


@dataclass(frozen=True)
class VersionRecord:
    unity_line: str
    tested_versions: tuple[str, ...]
    levels: dict[str, LevelRecord]
    source: str = ""


@dataclass
class Records:
    records: list[VersionRecord] = field(default_factory=list)

    @classmethod
    def load(cls, directory: Path | str) -> Records:
        directory = Path(directory)
        records: list[VersionRecord] = []
        if not directory.is_dir():
            return cls(records)
        for path in sorted(directory.glob("*.json")):
            records.append(_load_record(path))
        return cls(records)

    def for_version(self, version: UnityVersion | None) -> VersionRecord | None:
        if version is None:
            return None
        for record in self.records:
            if record.unity_line == version.line:
                return record
        return None

    @property
    def lines(self) -> list[str]:
        return sorted(record.unity_line for record in self.records)


def _load_record(path: Path) -> VersionRecord:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise RecordError(f"{path}: {error}") from error
    if not isinstance(data, dict):
        raise RecordError(f"{path}: record must be an object")
    if data.get("schema") != 1:
        raise RecordError(f"{path}: unsupported schema {data.get('schema')!r}")
    line = data.get("unity_line")
    if not isinstance(line, str) or not line:
        raise RecordError(f"{path}: unity_line is required")
    levels_data = data.get("levels")
    if not isinstance(levels_data, dict):
        raise RecordError(f"{path}: levels is required")
    levels: dict[str, LevelRecord] = {}
    for level in ASSESSMENT_LEVELS:
        entry = levels_data.get(level)
        if not isinstance(entry, dict):
            raise RecordError(f"{path}: levels.{level} is required")
        status = entry.get("status")
        if status not in RECORD_STATUSES:
            raise RecordError(f"{path}: levels.{level}.status {status!r} is not a known status")
        evidence = entry.get("evidence", [])
        if not isinstance(evidence, list) or not all(isinstance(item, str) for item in evidence):
            raise RecordError(f"{path}: levels.{level}.evidence must be a list of strings")
        levels[level] = LevelRecord(
            status=status,
            evidence=tuple(evidence),
            notes=str(entry.get("notes", "")),
        )
    tested = data.get("tested_versions", [])
    if not isinstance(tested, list):
        raise RecordError(f"{path}: tested_versions must be a list")
    return VersionRecord(
        unity_line=line,
        tested_versions=tuple(str(item) for item in tested),
        levels=levels,
        source=path.name,
    )


@dataclass(frozen=True)
class LevelAssessment:
    status: str
    reasons: tuple[str, ...] = ()

    def as_dict(self) -> dict[str, object]:
        return {"status": self.status, "reasons": list(self.reasons)}


@dataclass
class CompatibilityAssessment:
    unity_version: UnityVersion | None
    record: VersionRecord | None
    levels: dict[str, LevelAssessment]

    def as_dict(self) -> dict[str, object]:
        return {
            "unity_version": str(self.unity_version) if self.unity_version else None,
            "unity_line": self.unity_version.line if self.unity_version else None,
            "record": self.record.source if self.record else None,
            "levels": {level: self.levels[level].as_dict() for level in ASSESSMENT_LEVELS},
        }


def assess(scan: ProjectScan, records: Records) -> CompatibilityAssessment:
    version = scan.unity_version
    record = records.for_version(version)

    if version is None:
        note = "the project does not declare a Unity version"
        return CompatibilityAssessment(
            unity_version=None,
            record=None,
            levels={level: LevelAssessment("unknown", (note,)) for level in ASSESSMENT_LEVELS},
        )
    if record is None:
        note = (
            f"no compatibility record for Unity {version.line}; "
            f"recorded lines: {', '.join(records.lines) or 'none'}"
        )
        return CompatibilityAssessment(
            unity_version=version,
            record=None,
            levels={level: LevelAssessment("unknown", (note,)) for level in ASSESSMENT_LEVELS},
        )

    levels: dict[str, LevelAssessment] = {}
    for level in ASSESSMENT_LEVELS:
        entry = record.levels[level]
        status = entry.status
        reasons: list[str] = []
        if entry.notes:
            reasons.append(entry.notes)
        if not entry.evidence and status in {"verified", "partial"}:
            status = "unverified"
            reasons.append("the record claims this level without evidence")
        levels[level] = LevelAssessment(status, tuple(reasons))

    if scan.errors:
        broken = ", ".join(sorted({issue.code for issue in scan.errors}))
        for level in ("project_open", "editor", "build"):
            current = levels[level]
            if STATUS_RANK[current.status] > STATUS_RANK["partial"]:
                levels[level] = LevelAssessment(
                    "partial",
                    current.reasons
                    + (f"the project has errors that block a clean import: {broken}",),
                )
    runtime_rank = STATUS_RANK[levels["runtime"].status]
    if not scan.is_reference_safe and runtime_rank > STATUS_RANK["unverified"]:
        levels["runtime"] = LevelAssessment(
            "unverified",
            levels["runtime"].reasons
            + ("asset references may not resolve, so a build would be unreliable",),
        )

    return CompatibilityAssessment(unity_version=version, record=record, levels=levels)
