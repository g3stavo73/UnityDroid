"""Command line entry point: ``python -m unitydroid_automation``."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from unitydroid_automation.compat import RecordError, Records, assess
from unitydroid_automation.project import ScanError, scan_project
from unitydroid_automation.report import render_markdown

DEFAULT_RECORDS = Path(__file__).resolve().parents[2] / "compat" / "records"


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="unitydroid-automation",
        description="Validate a Unity project and report UnityDroid compatibility.",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    scan = subparsers.add_parser("scan", help="validate a Unity project directory")
    scan.add_argument("project", type=Path)
    scan.add_argument("--json", type=Path, help="write the machine-readable report here")
    scan.add_argument("--markdown", type=Path, help="write the human-readable report here")
    scan.add_argument(
        "--records",
        type=Path,
        default=DEFAULT_RECORDS,
        help=f"compatibility record directory (default: {DEFAULT_RECORDS})",
    )
    scan.add_argument(
        "--fail-on-warnings",
        action="store_true",
        help="exit with 1 when warnings are present, not only on errors",
    )
    scan.add_argument("--quiet", action="store_true", help="do not print the summary")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    arguments = parser.parse_args(argv)
    if arguments.command != "scan":
        parser.error("unknown command")

    try:
        records = Records.load(arguments.records)
    except RecordError as error:
        print(f"invalid compatibility record: {error}", file=sys.stderr)
        return 2

    try:
        scan = scan_project(arguments.project)
    except ScanError as error:
        print(f"cannot scan project: {error}", file=sys.stderr)
        return 2

    assessment = assess(scan, records)
    payload = {
        "scan": scan.as_dict(),
        "compatibility": assessment.as_dict(),
    }

    if arguments.json:
        arguments.json.parent.mkdir(parents=True, exist_ok=True)
        arguments.json.write_text(
            json.dumps(payload, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )
    if arguments.markdown:
        arguments.markdown.parent.mkdir(parents=True, exist_ok=True)
        arguments.markdown.write_text(render_markdown(scan, assessment), encoding="utf-8")

    if not arguments.quiet:
        version = str(scan.unity_version) if scan.unity_version else "unknown"
        levels = " ".join(
            f"{level}={assessment.levels[level].status}" for level in assessment.levels
        )
        print(
            f"unity {version}: {len(scan.errors)} errors, {len(scan.warnings)} warnings; {levels}"
        )
        for issue in scan.issues[:10]:
            print(f"  [{issue.severity}] {issue.code}: {issue.path}")

    if scan.errors:
        return 1
    if arguments.fail_on_warnings and scan.warnings:
        return 1
    return 0
