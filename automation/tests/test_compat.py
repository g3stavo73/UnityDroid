import json
from pathlib import Path

import pytest

from unitydroid_automation.compat import (
    ASSESSMENT_LEVELS,
    RecordError,
    Records,
    assess,
)
from unitydroid_automation.project import scan_project
from unitydroid_automation.unity_version import UnityVersion


def write_record(directory: Path, name: str, **overrides) -> Path:
    record = {
        "schema": 1,
        "unity_line": "2022.3",
        "tested_versions": ["2022.3.62f3"],
        "levels": {
            level: {
                "status": "verified",
                "evidence": ["automation/tests/test_project.py"],
                "notes": "",
            }
            for level in ASSESSMENT_LEVELS
        },
    }
    record.update(overrides)
    path = directory / name
    path.write_text(json.dumps(record), encoding="utf-8")
    return path


def test_repository_records_load(records_dir):
    records = Records.load(records_dir)
    assert {"2021.3", "2022.3", "6000.0"} <= set(records.lines)
    record = records.for_version(UnityVersion.parse("2022.3.62f3"))
    assert record is not None
    assert record.levels["project_open"].status == "partial"


def test_missing_directory_yields_no_records(tmp_path):
    assert Records.load(tmp_path / "absent").records == []


def test_rejects_unknown_status(tmp_path):
    write_record(tmp_path, "bad.json")
    data = json.loads((tmp_path / "bad.json").read_text(encoding="utf-8"))
    data["levels"]["runtime"]["status"] = "probably-fine"
    (tmp_path / "bad.json").write_text(json.dumps(data), encoding="utf-8")
    with pytest.raises(RecordError):
        Records.load(tmp_path)


def test_rejects_unsupported_schema(tmp_path):
    write_record(tmp_path, "bad.json", schema=2)
    with pytest.raises(RecordError):
        Records.load(tmp_path)


def test_claim_without_evidence_is_downgraded(tmp_path, clean_project):
    write_record(tmp_path, "2022.3.json")
    data = json.loads((tmp_path / "2022.3.json").read_text(encoding="utf-8"))
    data["levels"]["runtime"]["evidence"] = []
    (tmp_path / "2022.3.json").write_text(json.dumps(data), encoding="utf-8")

    assessment = assess(scan_project(clean_project), Records.load(tmp_path))
    assert assessment.levels["runtime"].status == "unverified"
    assert any("without evidence" in reason for reason in assessment.levels["runtime"].reasons)
    assert assessment.levels["project_open"].status == "verified"


def test_broken_metadata_caps_the_assessment(tmp_path, sample_project):
    write_record(tmp_path, "2022.3.json")
    assessment = assess(scan_project(sample_project), Records.load(tmp_path))
    assert assessment.levels["project_open"].status == "partial"
    assert assessment.levels["editor"].status == "partial"
    assert assessment.levels["build"].status == "partial"
    assert assessment.levels["runtime"].status == "unverified"
    assert any("missing_meta" in reason for reason in assessment.levels["project_open"].reasons)


def test_assessment_never_upgrades_a_level(tmp_path, sample_project):
    write_record(tmp_path, "2022.3.json")
    data = json.loads((tmp_path / "2022.3.json").read_text(encoding="utf-8"))
    data["levels"]["runtime"] = {
        "status": "not_attempted",
        "evidence": [],
        "notes": "no player path exists yet",
    }
    (tmp_path / "2022.3.json").write_text(json.dumps(data), encoding="utf-8")

    assessment = assess(scan_project(sample_project), Records.load(tmp_path))
    # Broken references cannot lift a level that was never attempted.
    assert assessment.levels["runtime"].status == "not_attempted"


def test_unrecorded_line_is_unknown(tmp_path, clean_project):
    write_record(tmp_path, "2022.3.json")
    records = Records.load(tmp_path)
    assessment = assess(scan_project(clean_project), Records())
    assert assessment.levels["project_open"].status == "unknown"
    runtime_reasons = assessment.levels["runtime"].reasons
    assert any("no compatibility record" in reason for reason in runtime_reasons)
    assert records.lines == ["2022.3"]


def test_project_without_version_is_unknown(records_dir, tmp_path):
    (tmp_path / "Assets").mkdir()
    (tmp_path / "ProjectSettings").mkdir()
    scan = scan_project(tmp_path)
    assessment = assess(scan, Records.load(records_dir))
    assert assessment.levels["project_open"].status == "unknown"
    assert any("does not declare" in reason for reason in assessment.levels["editor"].reasons)


def test_assessment_serialises_to_json(records_dir, sample_project):
    assessment = assess(scan_project(sample_project), Records.load(records_dir))
    payload = assessment.as_dict()
    assert payload["unity_line"] == "2022.3"
    assert payload["record"] == "unity-2022.3.json"
    assert set(payload["levels"]) == set(ASSESSMENT_LEVELS)
    json.dumps(payload)
