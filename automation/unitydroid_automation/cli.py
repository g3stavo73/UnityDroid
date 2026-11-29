"""Command line entry point: ``python -m unitydroid_automation``."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from unitydroid_automation.artifacts import ArtifactError, inspect_path
from unitydroid_automation.compat import RecordError, Records, assess
from unitydroid_automation.project import ScanError, scan_project
from unitydroid_automation.report import render_markdown
from unitydroid_automation.scene import SceneError, parse_scene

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

    inspect = subparsers.add_parser(
        "inspect",
        help="inspect a player artifact the user built (APK or ELF shared object)",
    )
    inspect.add_argument("artifact", type=Path)
    inspect.add_argument("--json", type=Path, help="write the inspection report here")
    inspect.add_argument("--quiet", action="store_true", help="do not print the summary")

    scene = subparsers.add_parser(
        "inspect-scene",
        help="read a Unity text scene or prefab and print its hierarchy",
    )
    scene.add_argument("scene", type=Path)
    scene.add_argument("--json", type=Path, help="write the scene report here")
    scene.add_argument("--quiet", action="store_true", help="do not print the hierarchy")
    scene.add_argument(
        "--keep-raw",
        action="store_true",
        help="retain each object's YAML verbatim, including fields this reader ignores",
    )
    return parser


def _inspect_scene(arguments: argparse.Namespace) -> int:
    try:
        report = parse_scene(arguments.scene, keep_raw=arguments.keep_raw)
    except SceneError as error:
        print(f"cannot read scene: {error}", file=sys.stderr)
        return 2

    if arguments.json:
        arguments.json.parent.mkdir(parents=True, exist_ok=True)
        arguments.json.write_text(
            json.dumps(report.as_dict(), indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )
    if not arguments.quiet:
        hierarchy = report.hierarchy_text()
        if hierarchy:
            print(hierarchy)
        print(
            f"{report.object_count} objects, {report.game_objects} GameObjects, "
            f"{len(report.issues)} issues"
        )
        for issue in report.issues:
            print(f"  [{issue.code}] {issue.detail}")
    return 1 if report.error_count else 0


def _inspect(arguments: argparse.Namespace) -> int:
    try:
        payload = inspect_path(arguments.artifact)
    except ArtifactError as error:
        print(f"cannot inspect artifact: {error}", file=sys.stderr)
        return 2

    if arguments.json:
        arguments.json.parent.mkdir(parents=True, exist_ok=True)
        arguments.json.write_text(
            json.dumps(payload, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )

    verdict = payload.get("verdict", "unknown")
    if not arguments.quiet:
        print(f"{payload.get('kind', 'unknown')}: {arguments.artifact}")
        print(f"  {verdict}")
        if payload.get("kind") == "elf":
            needs = payload.get("needs") or []
            print(f"  machine={payload['machine']} type={payload['type']} needs={len(needs)}")
        if payload.get("kind") == "apk":
            print(f"  abis={payload['abis']} dex={payload['dex_files']}")
        for artifact in payload.get("artifacts", []):
            print(f"  {artifact.get('verdict', 'unknown')}  {artifact.get('path')}")

    if payload.get("kind") == "elf":
        return 0 if payload.get("android_arm64") else 1
    if payload.get("kind") == "apk":
        return 0 if payload.get("arm64_ready") else 1
    if payload.get("kind") == "directory":
        artifacts = payload.get("artifacts", [])
        return 0 if artifacts and all(item.get("android_arm64") for item in artifacts) else 1
    return 1


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    arguments = parser.parse_args(argv)
    if arguments.command == "inspect":
        return _inspect(arguments)
    if arguments.command == "inspect-scene":
        return _inspect_scene(arguments)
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
