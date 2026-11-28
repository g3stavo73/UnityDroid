import json

from unitydroid_automation.cli import main
from unitydroid_automation.compat import Records, assess
from unitydroid_automation.project import scan_project
from unitydroid_automation.report import render_markdown


def test_markdown_contains_integrity_and_compatibility(records_dir, sample_project):
    scan = scan_project(sample_project)
    markdown = render_markdown(scan, assess(scan, Records.load(records_dir)))
    assert markdown.startswith("# UnityDroid project report")
    assert "2022.3.62f3" in markdown
    assert "| missing_meta | 1 |" in markdown
    assert "| Open the project | partial |" in markdown
    assert "unity-2022.3.json" in markdown


def test_markdown_without_records_says_unknown(tmp_path, clean_project):
    scan = scan_project(clean_project)
    markdown = render_markdown(scan, assess(scan, Records()))
    assert "`unknown`" in markdown
    assert "No compatibility record matched this project." in markdown


def test_cli_writes_reports_and_fails_on_errors(tmp_path, records_dir, sample_project):
    json_path = tmp_path / "out" / "report.json"
    markdown_path = tmp_path / "out" / "report.md"
    exit_code = main(
        [
            "scan",
            str(sample_project),
            "--records",
            str(records_dir),
            "--json",
            str(json_path),
            "--markdown",
            str(markdown_path),
            "--quiet",
        ]
    )
    assert exit_code == 1
    payload = json.loads(json_path.read_text(encoding="utf-8"))
    assert payload["scan"]["unity_version"] == "2022.3.62f3"
    assert payload["compatibility"]["levels"]["project_open"]["status"] == "partial"
    assert markdown_path.is_file()


def test_cli_passes_on_clean_project(tmp_path, records_dir, clean_project):
    exit_code = main(["scan", str(clean_project), "--records", str(records_dir), "--quiet"])
    assert exit_code == 0


def test_cli_can_fail_on_warnings(tmp_path, records_dir, clean_project):
    (clean_project / "Assets" / "Orphan.txt.meta").write_text(
        "fileFormatVersion: 2\nguid: cccccccccccccccccccccccccccccccc\n", encoding="utf-8"
    )
    assert main(["scan", str(clean_project), "--records", str(records_dir), "--quiet"]) == 0
    assert (
        main(
            [
                "scan",
                str(clean_project),
                "--records",
                str(records_dir),
                "--quiet",
                "--fail-on-warnings",
            ]
        )
        == 1
    )


def test_cli_reports_unreadable_project(tmp_path, records_dir):
    assert main(["scan", str(tmp_path / "missing"), "--records", str(records_dir)]) == 2


def test_cli_reports_invalid_records(tmp_path, clean_project):
    (tmp_path / "bad.json").write_text("{\"schema\": 99}", encoding="utf-8")
    exit_code = main(["scan", str(clean_project), "--records", str(tmp_path), "--quiet"])
    assert exit_code == 2
