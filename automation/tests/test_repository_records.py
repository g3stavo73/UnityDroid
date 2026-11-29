"""Guards the records shipped in ``compat/records`` against drift."""

from __future__ import annotations

import re
from pathlib import Path

import pytest

from unitydroid_automation.compat import ASSESSMENT_LEVELS, Records

REPO_ROOT = Path(__file__).resolve().parents[2]
RECORDS_DIR = REPO_ROOT / "compat" / "records"


@pytest.fixture(scope="module")
def records() -> Records:
    return Records.load(RECORDS_DIR)


def test_repository_records_load(records: Records) -> None:
    assert records.records, "compat/records must contain at least one record"
    assert records.lines == ["2021.3", "2022.3", "6000.0"]


def test_record_file_name_matches_unity_line(records: Records) -> None:
    for record in records.records:
        assert re.fullmatch(r"\d+\.\d+", record.unity_line), record.source
        assert record.source == f"unity-{record.unity_line}.json"


def test_evidence_paths_exist(records: Records) -> None:
    missing = [
        f"{record.source}:{level}:{path}"
        for record in records.records
        for level in ASSESSMENT_LEVELS
        for path in record.levels[level].evidence
        if not (REPO_ROOT / path).exists()
    ]
    assert not missing, f"evidence paths do not exist: {missing}"
