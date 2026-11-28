import json

import pytest

from unitydroid_automation.project import ScanError, scan_project

EXPECTED_CODES = {
    "missing_meta",
    "orphan_meta",
    "duplicate_guid",
    "invalid_guid",
    "missing_guid",
    "unresolved_reference",
}


def codes(scan):
    return {issue.code for issue in scan.issues}


def test_sample_project_reports_every_seeded_defect(sample_project):
    scan = scan_project(sample_project)
    assert str(scan.unity_version) == "2022.3.62f3"
    assert scan.revision_hash == "1234567890ab"
    assert codes(scan) >= EXPECTED_CODES
    assert not scan.is_reference_safe


def test_missing_meta_points_at_the_asset(sample_project):
    scan = scan_project(sample_project)
    paths = [issue.path for issue in scan.issues if issue.code == "missing_meta"]
    assert paths == ["Assets/Art/Legacy.png"]


def test_duplicate_guid_names_the_other_owner(sample_project):
    scan = scan_project(sample_project)
    issue = next(issue for issue in scan.issues if issue.code == "duplicate_guid")
    assert issue.path == "Assets/Materials/Broken.mat.meta"
    assert "Red.mat.meta" in issue.message


def test_invalid_and_missing_guids_are_separate_codes(sample_project):
    scan = scan_project(sample_project)
    by_code = {issue.code: issue for issue in scan.issues}
    assert by_code["invalid_guid"].path == "Assets/Materials/Bad.mat.meta"
    assert by_code["missing_guid"].path == "Assets/Materials/NoGuid.mat.meta"


def test_builtin_guids_are_not_reported_as_unresolved(sample_project):
    scan = scan_project(sample_project)
    unresolved = [issue for issue in scan.issues if issue.code == "unresolved_reference"]
    assert len(unresolved) == 1
    assert "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee" in unresolved[0].message
    assert "0000000000000000f000000000000000" not in unresolved[0].message


def test_references_to_known_assets_resolve(sample_project):
    scan = scan_project(sample_project)
    # The scene points at the player script and the red material, plus one
    # dangling GUID and one built-in GUID.
    assert scan.references_checked == 4
    assert "11111111111111111111111111111111" in scan.guid_index
    assert "33333333333333333333333333333333" in scan.guid_index


def test_manifest_dependencies_are_read(sample_project):
    scan = scan_project(sample_project)
    assert scan.package_dependencies == {
        "com.unity.modules.ui": "1.0.0",
        "com.unity.ugui": "1.0.0",
    }


def test_clean_project_has_no_errors(clean_project):
    scan = scan_project(clean_project)
    assert scan.errors == []
    assert scan.warnings == []
    assert scan.is_reference_safe
    assert scan.asset_files == 1
    assert scan.asset_folders == 1
    assert scan.meta_files == 2


def test_scan_is_deterministic(sample_project):
    first = scan_project(sample_project).as_dict()
    second = scan_project(sample_project).as_dict()
    assert first == second
    assert json.dumps(first, sort_keys=True) == json.dumps(second, sort_keys=True)


def test_missing_directory_raises(tmp_path):
    with pytest.raises(ScanError):
        scan_project(tmp_path / "does-not-exist")


def test_reports_missing_layout(tmp_path):
    scan = scan_project(tmp_path)
    assert {"missing_assets_directory", "missing_project_settings"} <= codes(scan)


def test_version_errors_do_not_crash_the_scan(tmp_path):
    (tmp_path / "Assets").mkdir()
    (tmp_path / "ProjectSettings").mkdir()
    (tmp_path / "ProjectSettings" / "ProjectVersion.txt").write_text(
        "m_EditorVersion: garbage\n", encoding="utf-8"
    )
    scan = scan_project(tmp_path)
    assert "invalid_project_version" in codes(scan)
    assert scan.unity_version is None


def test_ignored_asset_names_need_no_meta(tmp_path):
    (tmp_path / "Assets").mkdir()
    (tmp_path / "ProjectSettings").mkdir()
    (tmp_path / "Assets" / ".hidden").write_text("x", encoding="utf-8")
    (tmp_path / "Assets" / "backup~").write_text("x", encoding="utf-8")
    scan_code = {issue.code for issue in scan_project(tmp_path).issues}
    assert "missing_meta" not in scan_code


def test_issue_severity_is_sorted_errors_first(sample_project):
    scan = scan_project(sample_project)
    severities = [issue.severity for issue in scan.issues]
    assert severities == sorted(severities, key={"error": 0, "warning": 1, "info": 2}.get)
